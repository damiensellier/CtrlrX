// Minimal standalone VST3 test host, deliberately NOT linked against CtrlrX / SharedCode.
// Loads two exported .vst3 bundles simultaneously in the same process via juce::VST3PluginFormat
// and prints each instance's parameter names and editor dimensions so tests can verify that
// multiple exported CtrlrX panels sharing one host process each load their own embedded panel.

#include <iostream>
#include <memory>
#include <vector>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_events/juce_events.h>
#include <juce_gui_basics/juce_gui_basics.h>

int main(int argc, char* argv[])
{
    if (argc < 3)
    {
        std::cerr << "Usage: CtrlrVst3HostProbe <first.vst3> <second.vst3>" << std::endl;
        return 2;
    }

    juce::ScopedJuceInitialiser_GUI juceGui;
    juce::MessageManager::getInstance()->setCurrentThreadAsMessageThread();

    juce::VST3PluginFormat vst3Format;
    std::vector<std::unique_ptr<juce::AudioPluginInstance>> instances;
    std::vector<std::unique_ptr<juce::AudioProcessorEditor>> editors;

    for (int idx = 1; idx < argc; ++idx)
    {
        const juce::String bundlePath = juce::String::fromUTF8(argv[idx]);
        juce::OwnedArray<juce::PluginDescription> types;
        vst3Format.findAllTypesForFile(types, bundlePath);
        if (types.isEmpty())
        {
            std::cerr << "HOST ERROR: No VST3 plugin types found in " << bundlePath << std::endl;
            return 1;
        }

        juce::String errorMessage;
        auto instance = vst3Format.createInstanceFromDescription(*types[0], 44100.0, 512, errorMessage);
        if (instance == nullptr)
        {
            std::cerr << "HOST ERROR: createPluginInstance failed for " << bundlePath
                      << ": " << errorMessage << std::endl;
            return 1;
        }

        // Pump briefly so any async panel / UI init settles.
        juce::MessageManager::getInstance()->runDispatchLoopUntil(50);

        std::unique_ptr<juce::AudioProcessorEditor> editor(instance->createEditorIfNeeded());
        juce::MessageManager::getInstance()->runDispatchLoopUntil(50);

        const auto& params = instance->getParameters();
        juce::String paramSummary;
        for (int p = 0; p < juce::jmin(4, params.size()); ++p)
        {
            if (p > 0)
                paramSummary << ",";
            paramSummary << params[p]->getName(128);
        }

        const int edW = editor != nullptr ? editor->getWidth() : 0;
        const int edH = editor != nullptr ? editor->getHeight() : 0;

        std::cout << "INSTANCE " << (idx - 1)
                  << "|desc=" << types[0]->name
                  << "|editor=" << edW << "x" << edH
                  << "|params=" << paramSummary << std::endl;

        editors.push_back(std::move(editor));
        instances.push_back(std::move(instance));
    }

    // Release editors before instances while both plugins were alive together in this process.
    for (size_t i = 0; i < editors.size(); ++i)
    {
        if (editors[i] != nullptr)
        {
            instances[i]->editorBeingDeleted(editors[i].get());
            editors[i].reset();
        }
    }
    instances.clear();
    return 0;
}
