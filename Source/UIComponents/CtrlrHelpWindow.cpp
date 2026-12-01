/*
  ==============================================================================

    CtrlrHelpWindow.cpp
    Created: 11 Dec 2025 12:43:29pm
    Author:  zan64

  ==============================================================================
*/

#include "CtrlrHelpWindow.h"
#include "CtrlrWindowManagers/CtrlrDialogWindow.h"

namespace {
const int BAR_HEIGHT = 32; // the Back button's bar
}

CtrlrHelpWindow::CtrlrHelpWindow(CtrlrGenericHelp::Sources sources) : help(new CtrlrGenericHelp(std::move(sources)))
{
    viewport.setViewedComponent(help, true);
    viewport.setScrollBarsShown(true, true);

    // Windows scrollbar visibility fix (safe on Linux)
    viewport.setLookAndFeel(&helpLookAndFeel);
    addAndMakeVisible(viewport);

    backButton.setEnabled(false);
    backButton.onClick = [this] { help->goBack(); };
    addAndMakeVisible(backButton);

    help->onDocumentChanged = [this] { documentChanged(); };
    setSize(800, 600);
}

CtrlrHelpWindow::~CtrlrHelpWindow()
{
    window.reset(); // it shows this component, which it doesn't own
    viewport.setLookAndFeel(nullptr);
}

bool CtrlrHelpWindow::show(const juce::String &path, const juce::String &title, juce::Component *centreAround,
                           const juce::String &section)
{
    if (!help->showDocument(path, title, section))
        return false;

    if (window == nullptr) {
        window.reset(CtrlrDialogWindow::showNonModalDialog(help->getTitle(), this, juce::Colours::white, true, true,
                                                           centreAround));
        window->setResizeLimits(400, 300, 4096, 4096);
    }

    documentChanged();
    window->setVisible(true);
    window->toFront(true);
    help->scrollToSection(section); // again: the new window may have changed the layout
    return true;
}

void CtrlrHelpWindow::documentChanged()
{
    backButton.setEnabled(help->canGoBack());
    if (window != nullptr)
        window->setName(help->getTitle());
}

void CtrlrHelpWindow::resized()
{
    auto area = getLocalBounds();
    auto bar = area.removeFromTop(BAR_HEIGHT).reduced(4);
    backButton.setBounds(bar.removeFromLeft(80));
    viewport.setBounds(area);
}
