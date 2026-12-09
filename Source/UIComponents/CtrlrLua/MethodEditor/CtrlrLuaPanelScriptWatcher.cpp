#include "stdafx.h"
#include "CtrlrLuaPanelScriptWatcher.h"

CtrlrLuaPanelScriptWatcher::CtrlrLuaPanelScriptWatcher(const juce::File &scriptsFolder,
                                                       std::function<void(const juce::File &)> onFileChanged,
                                                       int intervalMs)
    : folder(scriptsFolder), callback(std::move(onFileChanged))
{
    for (const auto &file : folder.findChildFiles(juce::File::findFiles, true, "*.lua"))
        stamps[file] = stampOf(file);

    startTimer(intervalMs);
}

CtrlrLuaPanelScriptWatcher::~CtrlrLuaPanelScriptWatcher() { stopTimer(); }

// The size as well as the time: two writes within one tick of the file system's clock have the
// same time.
CtrlrLuaPanelScriptWatcher::Stamp CtrlrLuaPanelScriptWatcher::stampOf(const juce::File &file)
{
    return {file.getLastModificationTime().toMilliseconds(), file.getSize()};
}

void CtrlrLuaPanelScriptWatcher::fileWritten(const juce::File &file)
{
    if (file.isAChildOf(folder))
    {
        stamps[file] = stampOf(file);
        missingLooks.erase(file);
    }
}

void CtrlrLuaPanelScriptWatcher::checkNow()
{
    if (!folder.isDirectory())
        return; // the whole folder gone: no method is taken away for that

    const juce::Array<juce::File> files = folder.findChildFiles(juce::File::findFiles, true, "*.lua");
    juce::Array<juce::File> changed;

    for (const auto &file : files)
    {
        const Stamp now = stampOf(file);
        auto it = stamps.find(file);

        if (it == stamps.end())
        {
            stamps[file] = now;
        }
        else if (it->second != now)
        {
            it->second = now;
            changed.add(file);
        }
    }

    for (auto it = stamps.begin(); it != stamps.end();)
    {
        if (files.contains(it->first))
        {
            missingLooks.erase(it->first);
            ++it;
        }
        else if (++missingLooks[it->first] >= 2)
        {
            missingLooks.erase(it->first);
            changed.add(it->first);
            it = stamps.erase(it);
        }
        else
        {
            ++it;
        }
    }

    // After the bookkeeping, and with a copy: the callback may write files or delete this watcher.
    const auto report = callback;
    for (const auto &file : changed)
    {
        if (report)
            report(file);
    }
}
