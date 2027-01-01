#ifndef CTRLR_LINUX_H
#define CTRLR_LINUX_H

#include "CtrlrNative.h"

class CtrlrManager;

class CtrlrLinux : public CtrlrNative
{
	public:
		CtrlrLinux(CtrlrManager &_owner);
		~CtrlrLinux();
		using CtrlrNative::exportWithDefaultPanel;
		void exportWithDefaultPanel(CtrlrPanel*  panelToWrite, const bool isRestricted, const bool signPanel,
		                            std::function<void (juce::Result)> callback) override;
		void exportWithDefaultPanel(CtrlrPanel *panelToWrite, const CtrlrExportOptions &options,
		                            std::function<void (juce::Result)> callback) override;
		const Result getDefaultPanel(MemoryBlock& dataToWrite) override;
		const Result getDefaultResources(MemoryBlock& dataToWrite) override;
        const Result sendKeyPressEvent(const KeyPress &event) override;
    private:
        void writeInstance(CtrlrPanel *panelToWrite, const File &me, File chosenFile,
                           const bool isVST3, const bool isVST2, const CtrlrExportOptions &options,
                           std::function<void (juce::Result)> callback);
        const Result writeInstanceData(CtrlrPanel *panelToWrite, const File &newMe, const bool isVST3, const bool isVST2,
                                       const MemoryBlock &panelExportData, const MemoryBlock &panelResourcesData);
        CtrlrManager &owner;
};

#endif
