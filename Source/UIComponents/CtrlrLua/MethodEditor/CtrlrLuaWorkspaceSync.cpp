#include "stdafx.h"
#include "CtrlrLuaWorkspaceSync.h"
#include "CtrlrIDs.h"
#include "CtrlrPanel/CtrlrPanel.h"
#include "CtrlrLuaManager.h"
#include "Methods/CtrlrLuaMethod.h"
#include "Methods/CtrlrLuaMethodManager.h"
#include "CtrlrLuaMethodEditor.h"
#include "CtrlrLuaMethodEditArea.h"

namespace
{
void collectMethods(const juce::ValueTree &parent, juce::Array<juce::ValueTree> &out)
{
    for (int i = 0; i < parent.getNumChildren(); ++i)
    {
        const juce::ValueTree child = parent.getChild(i);
        if (child.hasType(Ids::luaMethod))
            out.add(child);
        else if (child.hasType(Ids::luaMethodGroup))
            collectMethods(child, out);
    }
}
} // namespace

CtrlrLuaWorkspaceSync::CtrlrLuaWorkspaceSync(CtrlrLuaManager &luaManager, juce::ValueTree methodsRoot)
    : owner(luaManager), root(methodsRoot)
{
    // The methods that stayed in the panel when external editing was switched on were named in
    // that message already.
    juce::Array<juce::ValueTree> methods;
    collectMethods(root, methods);
    for (const auto &m : methods)
    {
        if ((int)m.getProperty(Ids::luaMethodSource) == (int)CtrlrLuaMethod::codeInProperty)
            reported.add(noteKey(m, owner.getWorkspaceFileFor(m)));
    }

    root.addListener(this);
}

CtrlrLuaWorkspaceSync::~CtrlrLuaWorkspaceSync()
{
    cancelPendingUpdate();
    root.removeListener(this);
}

void CtrlrLuaWorkspaceSync::syncNow()
{
    cancelPendingUpdate();
    handleAsyncUpdate();
}

void CtrlrLuaWorkspaceSync::valueTreePropertyChanged(juce::ValueTree &, const juce::Identifier &property)
{
    // Not the source path: the update writes it.
    if (property == Ids::name || property == Ids::luaMethodName)
        triggerAsyncUpdate();
}

// The exporter's key: on macOS and Windows, names that differ only in case are one file.
juce::String CtrlrLuaWorkspaceSync::keyOf(const juce::File &file) const
{
    return juce::File::areFileNamesCaseSensitive() ? file.getFullPathName() : file.getFullPathName().toLowerCase();
}

juce::String CtrlrLuaWorkspaceSync::noteKey(const juce::ValueTree &method, const juce::File &target)
{
    return method.getProperty(Ids::uuid).toString() + "|" + target.getFullPathName();
}

void CtrlrLuaWorkspaceSync::handleAsyncUpdate()
{
    if (syncing || owner.getWorkspaceInUse() == juce::File())
        return;

    const juce::ScopedValueSetter<bool> guard(syncing, true);
    CtrlrPanel &panel = owner.getOwner();

    juce::Array<juce::ValueTree> methods;
    collectMethods(root, methods);

    // The files that are linked now: a new method doesn't take one of them.
    juce::StringArray usedPaths;
    for (const auto &m : methods)
    {
        if (owner.isWorkspaceLink(m))
            usedPaths.add(keyOf(panel.getLuaMethodSourceFile(&m)));
    }

    juce::StringArray notes;

    for (auto &m : methods)
    {
        const juce::File target = owner.getWorkspaceFileFor(m);
        if (target == juce::File())
            continue; // Built-In, or no file name for the method or a folder name for its group

        const juce::String name = m.getProperty(Ids::luaMethodName).toString();

        if (owner.isWorkspaceLink(m))
        {
            const juce::File current = panel.getLuaMethodSourceFile(&m);
            if (current == target)
                continue;

            if (target.exists())
            {
                if (reported.addIfNotAlreadyThere(noteKey(m, target)))
                    notes.add(name + ": not moved, " + target.getFullPathName() + " exists already");
                continue;
            }

            if (target.getParentDirectory().createDirectory().failed() || !current.moveFileTo(target))
            {
                if (reported.addIfNotAlreadyThere(noteKey(m, target)))
                    notes.add(name + ": could not move " + current.getFullPathName() + " to " + target.getFullPathName());
                continue;
            }

            m.setProperty(Ids::luaMethodSourcePath, target.getFullPathName(), nullptr);
            usedPaths.removeString(keyOf(current));
            usedPaths.add(keyOf(target));
            owner.scriptFileWritten(target);
            owner.removeEmptyWorkspaceFolders(current.getParentDirectory());
        }
        else if ((int)m.getProperty(Ids::luaMethodSource) == (int)CtrlrLuaMethod::codeInProperty)
        {
            // A method added while external editing is on, or one that can have its file now.
            juce::StringArray methodNotes;
            juce::Result written = target.getParentDirectory().createDirectory();
            if (written.wasOk())
                written = panel.exportLuaMethodToWorkspace(target.getParentDirectory(), m, usedPaths, &methodNotes);
            if (written.failed())
                methodNotes.add(written.getErrorMessage());

            if (owner.isWorkspaceLink(m))
                owner.scriptFileWritten(target);

            // Kept in the panel, or an old file kept as .bak: said once.
            if (methodNotes.size() > 0 && reported.addIfNotAlreadyThere(noteKey(m, target)))
                notes.addArray(methodNotes);
        }
    }

    if (notes.isEmpty())
        return;

    if (CtrlrLuaMethodEditor *editor = owner.getMethodManager().getMethodEditor())
    {
        editor->getMethodEditArea()->insertOutput("Scripts folder:\n" + notes.joinIntoString("\n") + "\n",
                                                  juce::Colours::darkred);
    }
}
