/*
  ==============================================================================

    CtrlrLuaApiInspector.h
    Created: 19 Sep 2026 4:01:10pm
    Author:  zan64

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>

class CtrlrPanel;

// TextEditor that lets its owner intercept keys (Up/Down/Enter/Esc) before normal handling
class CtrlrApiSuggestEditor : public juce::TextEditor
{
public:
    std::function<bool (const juce::KeyPress&)> onKey;

    bool keyPressed (const juce::KeyPress& key) override
    {
        if (onKey && onKey (key))
            return true;
        return juce::TextEditor::keyPressed (key);
    }
};

// Lightweight, non-modal suggestion dropdown. Never takes keyboard focus.
class CtrlrApiSuggestionList : public juce::Component
{
public:
    static constexpr int rowHeight = 22;
    std::function<void (int)> onPick;

    CtrlrApiSuggestionList()
    {
        setWantsKeyboardFocus (false);
        setMouseClickGrabsKeyboardFocus (false); // clicking a row must not steal focus from the text field
    }

    void setItems (const juce::StringArray& newItems)
    {
        items = newItems;
        selected = 0;
        repaint();
    }
    int getNumItems() const { return items.size(); }
    juce::String getItem (int row) const { return items[row]; }
    int getSelectedRow() const { return selected; }
    void moveSelection (int delta)
    {
        if (items.isEmpty())
            return;
        selected = (selected + delta + items.size()) % items.size();
        repaint();
    }

    void paint (juce::Graphics& g) override;
    void mouseMove (const juce::MouseEvent& e) override;
    void mouseDown (const juce::MouseEvent& e) override;

private:
    juce::StringArray items;
    int selected = 0;
};

// Added v8.0.100 The Lua editor's "API Inspector" tab: the classes, methods and properties of
// CtrlrLuaApiLookup, with the inherited ones, a class search and a filter.
class CtrlrLuaApiInspector : public juce::Component,
                             private juce::TextEditor::Listener
{
public:
    explicit CtrlrLuaApiInspector (CtrlrPanel& _owner);
    ~CtrlrLuaApiInspector() override = default;

    void resized() override;
    void paint (juce::Graphics& g) override;
    void mouseDoubleClick (const juce::MouseEvent& event) override;

    /** Shows a class of the lookup, or the class of a Lua global (panel, utils, ...). */
    void inspectClass (const juce::String& className);
    void listAllClasses();
    void setFilterText (const juce::String& text);
    juce::String getOutputText() const { return outputDisplay.getText(); }

    /** What the search box suggests for a text, best first: the text itself if it is a global
        that holds an object of a class (panel, utils), then class names. */
    juce::StringArray getSuggestions (const juce::String& query);

private:
    void textEditorTextChanged (juce::TextEditor& editor) override;
    void textEditorReturnKeyPressed (juce::TextEditor& editor) override;
    void textEditorFocusLost (juce::TextEditor& editor) override;

    juce::String runLuaAndGetResult (const juce::String& luaScript);
    juce::String classOfGlobal (const juce::String& name);
    bool isMemberOfShownClass (const juce::String& name) const;
    void applyFilter();

    void updateSuggestions();
    void hideSuggestions();
    void acceptSuggestion (int row);
    bool handleClassInputKey (const juce::KeyPress& key);

    CtrlrPanel& owner;

    juce::StringArray classNamesCache;
    bool isAutoCompleting = false; // Guard flag to prevent feedback loops
    juce::String shownClass;       // the lookup class on display, empty for none
    juce::String rawOutput;        // unfiltered output, the filter works on it

    juce::Label classLabel { {}, "Class / Object:" };
    CtrlrApiSuggestEditor classInput;
    juce::TextButton inspectButton { "Inspect" };
    juce::TextButton listAllButton { "List All Classes" };
    juce::TextButton clearButton { "Clear" };
    juce::Label filterLabel { {}, "Filter:" };
    juce::TextEditor filterInput;
    juce::TextEditor outputDisplay;
    CtrlrApiSuggestionList suggestionList;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CtrlrLuaApiInspector)
};
