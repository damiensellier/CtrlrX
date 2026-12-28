#include "stdafx.h"
#include "CtrlrPanelPatchFile.h"
#include "CtrlrComponents/CtrlrComponent.h"
#include "CtrlrInlineUtilitiesGUI.h"
#include "CtrlrModulator/CtrlrModulator.h"
#include "CtrlrPanel.h"

namespace
{
    bool isLabel (CtrlrModulator &m)
    {
        return m.getComponent() != nullptr && m.getComponent()->getProperty (Ids::uiType).toString() == "uiLabel";
    }

    bool isNumber (const var &v)
    {
        return v.isInt() || v.isInt64() || v.isDouble() || v.isBool();
    }
}

var CtrlrPanelPatchFile::toJson (CtrlrPanel &panel)
{
    DynamicObject::Ptr root = new DynamicObject(), header = new DynamicObject(), patch = new DynamicObject(), labels = new DynamicObject();

    header->setProperty ("panelName", panel.getProperty (Ids::name));
    header->setProperty ("UID", panel.getProperty (Ids::panelUID));

    for (auto *m : panel.getModulators())
    {
        if (! (bool) m->getProperty (Ids::modulatorValueSaveToFile, true) || m->getName().isEmpty())
            continue;

        if (isLabel (*m)) // labels are static, but their text is part of a patch (its name, for example)
            labels->setProperty (m->getName(), m->getComponent()->getComponentText());
        else if (! m->isStatic())
            patch->setProperty (m->getName(), m->getModulatorValue());
    }

    root->setProperty ("header", header.get());
    root->setProperty ("patch", patch.get());
    root->setProperty ("labels", labels.get());
    return root.get();
}

bool CtrlrPanelPatchFile::isForPanel (const var &json, CtrlrPanel &panel)
{
    const String fileUID = json["header"]["UID"].toString(), fileName = json["header"]["panelName"].toString();
    const String panelUID = panel.getProperty (Ids::panelUID).toString(), panelName = panel.getProperty (Ids::name).toString();

    if (fileUID.isNotEmpty() && panelUID.isNotEmpty())
        return fileUID == panelUID;

    return fileName.isEmpty() || panelName.isEmpty() || fileName == panelName;
}

Result CtrlrPanelPatchFile::check (const var &json)
{
    if (json.getDynamicObject() == nullptr)
        return Result::fail ("This is not a patch file: it can't be read as JSON.");

    if (json["patch"].getDynamicObject() == nullptr && json["labels"].getDynamicObject() == nullptr)
        return Result::fail ("This is not a patch file: it has no \"patch\" and no \"labels\" section.");

    return Result::ok();
}

CtrlrPanelPatchFile::LoadResult CtrlrPanelPatchFile::apply (const var &json, CtrlrPanel &panel)
{
    LoadResult result;
    HashMap<String, CtrlrModulator *> modulators;

    for (auto *m : panel.getModulators())
        modulators.set (m->getName(), m);

    // The modulators must take the values as if they sent them, or their MIDI messages (and the next
    // snapshot) keep the old ones. So the output is paused, and gets its own state back afterwards.
    const var pausedBefore = panel.getProperty (Ids::panelMidiPauseOut);
    panel.setProperty (Ids::panelMidiPauseOut, true);
    const ScopeGuard restorePause { [&] { panel.setProperty (Ids::panelMidiPauseOut, pausedBefore); } };

    if (auto *patch = json["patch"].getDynamicObject())
    {
        for (const auto &entry : patch->getProperties())
        {
            CtrlrModulator *m = modulators[entry.name.toString()];

            if (m == nullptr || ! isNumber (entry.value))
            {
                result.notLoaded.add (entry.name.toString());
                continue;
            }

            m->getProcessor().setValueGeneric (CtrlrModulatorValue ((double) entry.value, CtrlrModulatorValue::changedByLua), true, false);
            m->getProcessor().handleUpdateNowIfNeeded(); // the component and the Lua callback, while the output is paused
            ++result.numValues;
        }
    }

    if (auto *labels = json["labels"].getDynamicObject())
    {
        for (const auto &entry : labels->getProperties())
        {
            CtrlrModulator *m = modulators[entry.name.toString()];

            if (m == nullptr || ! isLabel (*m))
            {
                result.notLoaded.add (entry.name.toString());
                continue;
            }

            m->getComponent()->setComponentText (entry.value.toString());
            ++result.numLabels;
        }
    }

    return result;
}

void CtrlrPanelPatchFile::saveWithDialog (CtrlrPanel &panel)
{
    WeakReference<CtrlrPanel> safePanel (&panel);
    const String text = JSON::toString (toJson (panel)); // the values of now, not of when the dialog closes
    const String fileName = File::createLegalFileName (panel.getProperty (Ids::name).toString() + "_Patch.json");

    FC::saveFileWithExtensionAsync ("Save patch", File::getSpecialLocation (File::userDocumentsDirectory).getChildFile (fileName), { ".json" },
                                    panel.getCtrlrManagerOwner().getProperty (Ids::ctrlrNativeFileDialogs), [safePanel, text] (const File &file) {
        if (safePanel.wasObjectDeleted() || file == File())
            return;

        if (file.replaceWithText (text))
            safePanel->notify ("Patch saved: " + file.getFileName(), nullptr, NotifySuccess);
        else
            safePanel->notify ("Can't write " + file.getFullPathName(), nullptr, NotifyFailure);
    });
}

void CtrlrPanelPatchFile::loadWithDialog (CtrlrPanel &panel)
{
    WeakReference<CtrlrPanel> safePanel (&panel);

    const auto load = [safePanel] (const File &file) {
        if (safePanel.wasObjectDeleted() || file == File())
            return;

        const var json = JSON::parse (file);
        const Result valid = check (json);

        if (valid.failed())
        {
            AW::showMessageBox (AlertWindow::WarningIcon, "Load patch", file.getFileName() + "\n\n" + valid.getErrorMessage());
            return;
        }

        if (! isForPanel (json, *safePanel))
        {
            const String uid = safePanel->getProperty (Ids::panelUID).toString();
            SystemClipboard::copyTextToClipboard (uid);
            AW::showMessageBox (AlertWindow::WarningIcon, "Load patch",
                                "This patch was made with another panel.\n\nPatch: " + json["header"]["panelName"].toString()
                                    + ", UID " + json["header"]["UID"].toString() + "\nPanel: "
                                    + safePanel->getProperty (Ids::name).toString() + ", UID " + uid
                                    + "\n\nIf it belongs to an older version of this panel, change the UID in the file. The UID of the panel is on the clipboard.");
            return;
        }

        const LoadResult result = apply (json, *safePanel);
        const String loaded = "Patch loaded: " + String (result.numValues) + " values, " + String (result.numLabels) + " labels";

        if (result.notLoaded.isEmpty())
            safePanel->notify (loaded, nullptr, NotifySuccess);
        else
            AW::showMessageBox (AlertWindow::WarningIcon, "Load patch",
                                loaded + ".\n\nNot loaded, " + String (result.notLoaded.size()) + ": "
                                    + result.notLoaded.joinIntoString (", ", 0, 20) + (result.notLoaded.size() > 20 ? ", ..." : ""));
    };

    AW::showOkCancelBox (AlertWindow::QuestionIcon, "Load patch", "This replaces the current values of the panel. No MIDI is sent.",
                         "Load...", "Cancel", nullptr, [safePanel, load] (bool confirmed) {
        if (confirmed && ! safePanel.wasObjectDeleted())
            FC::openFileAsync ("Load patch", File::getSpecialLocation (File::userDocumentsDirectory), "*.json",
                               safePanel->getCtrlrManagerOwner().getProperty (Ids::ctrlrNativeFileDialogs), load);
    });
}
