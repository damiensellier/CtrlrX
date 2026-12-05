/*
  ==============================================================================

    CtrlrLuaApiInspector.cpp
    Created: 19 Sep 2026 4:01:10pm
    Author:  zan64

  ==============================================================================
*/
#include "stdafx.h"
#include "CtrlrLuaApiInspector.h"
#include "CtrlrLuaApiLookup.h"
#include "CtrlrLuaManager.h"
#include "CtrlrPanel/CtrlrPanel.h"
#include <rapidfuzz/fuzz.hpp>

namespace
{
const char* const divider = "-----------------------------------------------------------------";
const char* const classListTitle = "Available Classes (double-click one to inspect):";

// A Lua name or a dotted path of names; nothing else is put into Lua code.
bool isLuaName (const juce::String& text)
{
    if (text.isEmpty())
        return false;

    for (const auto& part : juce::StringArray::fromTokens (text, ".", ""))
    {
        if (part.isEmpty() || !(juce::CharacterFunctions::isLetter (part[0]) || part[0] == '_'))
            return false;
        if (!part.containsOnly ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_"))
            return false;
    }
    return true;
}

juce::String formatMember (const char* marker, const ApiMethod& m)
{
    juce::String line;
    line << "    [" << marker << "] " << m.name << m.args;
    if (m.returns.isNotEmpty())
        line << " -> " << m.returns;
    return line << "\n";
}
} // namespace

//==============================================================================
void CtrlrApiSuggestionList::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::white);
    g.setFont (juce::FontOptions (14.0f));

    for (int i = 0; i < items.size(); ++i)
    {
        auto r = juce::Rectangle<int> (1, 1 + i * rowHeight, getWidth() - 2, rowHeight);
        if (i == selected)
        {
            g.setColour (juce::Colours::lightsteelblue);
            g.fillRect (r);
        }
        g.setColour (juce::Colours::black);
        g.drawText (items[i], r.reduced (6, 0), juce::Justification::centredLeft, true);
    }
    g.setColour (juce::Colours::grey);
    g.drawRect (getLocalBounds(), 1);
}

void CtrlrApiSuggestionList::mouseMove (const juce::MouseEvent& e)
{
    const int row = (e.y - 1) / rowHeight;
    if (juce::isPositiveAndBelow (row, items.size()) && row != selected)
    {
        selected = row;
        repaint();
    }
}

void CtrlrApiSuggestionList::mouseDown (const juce::MouseEvent& e)
{
    const int row = (e.y - 1) / rowHeight;
    if (juce::isPositiveAndBelow (row, items.size()) && onPick)
        onPick (row);
}

//==============================================================================
CtrlrLuaApiInspector::CtrlrLuaApiInspector (CtrlrPanel& _owner)
    : owner (_owner),
      classNamesCache (CtrlrLuaApiLookup::getInstance().getAllClassNames())
{
    addAndMakeVisible (classLabel);
    addAndMakeVisible (classInput);
    classInput.setTextToShowWhenEmpty ("e.g. MemoryBlock", juce::Colours::grey);
    classInput.addListener (this);
    classInput.onKey = [this] (const juce::KeyPress& key) { return handleClassInputKey (key); };

    addAndMakeVisible (inspectButton);
    inspectButton.onClick = [this] { inspectClass (classInput.getText().trim()); };

    addAndMakeVisible (listAllButton);
    listAllButton.onClick = [this] { listAllClasses(); };

    addAndMakeVisible (clearButton);
    clearButton.onClick = [this] {
        hideSuggestions();
        classInput.clear();
        filterInput.clear();
        shownClass = {};
        rawOutput = {};
        outputDisplay.clear();
    };

    addAndMakeVisible (filterLabel);
    addAndMakeVisible (filterInput);
    filterInput.setTextToShowWhenEmpty ("Filter methods...", juce::Colours::grey);
    filterInput.addListener (this);

    addAndMakeVisible (outputDisplay);
    outputDisplay.addMouseListener (this, false);
    outputDisplay.setMultiLine (true, true);
    outputDisplay.setReadOnly (true);
    outputDisplay.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 14.0f, juce::Font::plain));
    outputDisplay.setColour (juce::TextEditor::backgroundColourId, juce::Colours::white);
    outputDisplay.setColour (juce::TextEditor::textColourId, juce::Colours::black);
    outputDisplay.setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);

    suggestionList.onPick = [this] (int row) { acceptSuggestion (row); };
    addChildComponent (suggestionList); // hidden until there are matches
}

void CtrlrLuaApiInspector::resized()
{
    hideSuggestions();
    auto area = getLocalBounds().reduced (6);
    constexpr int rowHeight = 28;
    constexpr int gap = 6;

    auto topRow = area.removeFromTop (rowHeight);
    classLabel.setBounds (topRow.removeFromLeft (90));
    classInput.setBounds (topRow.removeFromLeft (160));
    topRow.removeFromLeft (gap);
    inspectButton.setBounds (topRow.removeFromLeft (70));
    topRow.removeFromLeft (gap);
    listAllButton.setBounds (topRow.removeFromLeft (110));
    topRow.removeFromLeft (gap);
    clearButton.setBounds (topRow.removeFromLeft (60));

    area.removeFromTop (gap);

    auto filterRow = area.removeFromTop (rowHeight);
    filterLabel.setBounds (filterRow.removeFromLeft (90));
    filterInput.setBounds (filterRow.removeFromLeft (160));

    area.removeFromTop (gap);
    outputDisplay.setBounds (area);
}

void CtrlrLuaApiInspector::paint (juce::Graphics& g)
{
    g.fillAll (findColour (juce::ResizableWindow::backgroundColourId));
}

void CtrlrLuaApiInspector::textEditorReturnKeyPressed (juce::TextEditor& editor)
{
    if (&editor == &classInput)
        inspectClass (classInput.getText().trim());
}

// A double-click on a member of the shown class filters for it; on a class name, or a global
// that holds an object of a class, it inspects that class.
void CtrlrLuaApiInspector::mouseDoubleClick (const juce::MouseEvent& event)
{
    if (event.eventComponent != &outputDisplay)
        return;

    const juce::String word = outputDisplay.getHighlightedText().trim().initialSectionContainingOnly (
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_");

    if (word.isEmpty())
        return;

    if (shownClass.isNotEmpty() && isMemberOfShownClass (word))
    {
        setFilterText (word);
        return;
    }

    if (CtrlrLuaApiLookup::getInstance().hasClass (word) || classOfGlobal (word).isNotEmpty())
    {
        classInput.setText (word, juce::dontSendNotification);
        inspectClass (word);
    }
}

juce::String CtrlrLuaApiInspector::runLuaAndGetResult (const juce::String& luaScript)
{
    lua_State* L = owner.getCtrlrLuaManager().getLuaState();
    if (!L)
        return "Error: Lua state is null.";

    const int topBefore = lua_gettop (L);

    if (luaL_dostring (L, luaScript.toRawUTF8()) != 0)
    {
        juce::String errorMsg = lua_tostring (L, -1);
        lua_settop (L, topBefore);
        return "Lua Error: " + errorMsg;
    }

    juce::String result;
    if (lua_gettop (L) > topBefore && lua_isstring (L, -1))
        result = lua_tostring (L, -1);

    lua_settop (L, topBefore);
    return result;
}

// The lookup class of the object a Lua global (or a dotted path) holds, e.g. "panel" gives
// "CtrlrPanel"; empty if it holds none.
juce::String CtrlrLuaApiInspector::classOfGlobal (const juce::String& name)
{
    if (!isLuaName (name))
        return {};

    juce::String script;
    script << "local ok, v = pcall (function () return " << name << " end)\n"
           << "if not ok or v == nil then return '' end\n"
           << "local info = class_info (v)\n"
           << "return info ~= nil and info.name or ''";

    const juce::String className = runLuaAndGetResult (script);
    return CtrlrLuaApiLookup::getInstance().hasClass (className) ? className : juce::String();
}

bool CtrlrLuaApiInspector::isMemberOfShownClass (const juce::String& name) const
{
    const auto& db = CtrlrLuaApiLookup::getInstance();
    juce::StringArray chain { shownClass };
    for (int level = 0; level < chain.size(); ++level)
    {
        const ApiClass* c = db.getClassInfo (chain[level]);
        if (c == nullptr)
            continue;
        for (const auto* list : { &c->methods, &c->staticMethods, &c->properties })
            for (const auto& m : *list)
                if (m.name == name)
                    return true;
        for (const auto& base : c->bases)
            chain.addIfNotAlreadyThere (base);
    }
    return false;
}

void CtrlrLuaApiInspector::textEditorTextChanged (juce::TextEditor& editor)
{
    if (&editor == &filterInput)
    {
        applyFilter();
        return;
    }

    if (&editor == &classInput && !isAutoCompleting)
        updateSuggestions();
}

void CtrlrLuaApiInspector::textEditorFocusLost (juce::TextEditor& editor)
{
    if (&editor == &classInput)
        hideSuggestions();
}

juce::StringArray CtrlrLuaApiInspector::getSuggestions (const juce::String& query)
{
    if (query.length() < 2)
        return {};

    struct Match
    {
        juce::String name;
        double score;
    };
    std::vector<Match> matches;
    const std::string queryStd = query.toStdString();

    for (const auto& className : classNamesCache)
    {
        double score = rapidfuzz::fuzz::partial_ratio (queryStd, className.toStdString());

        if (className.equalsIgnoreCase (query))
            score += 50.0; // exact name always wins, so Enter inspects what was typed
        else if (className.startsWithIgnoreCase (query))
            score += 20.0;

        if (score > 60.0)
            matches.push_back ({ className, score });
    }

    std::stable_sort (matches.begin(), matches.end(), [] (const Match& a, const Match& b) { return a.score > b.score; });

    juce::StringArray items;
    if (!CtrlrLuaApiLookup::getInstance().hasClass (query) && classOfGlobal (query).isNotEmpty())
        items.add (query); // Enter inspects the global, not the class most like its name
    for (size_t i = 0; items.size() < 8 && i < matches.size(); ++i)
        items.add (matches[i].name);
    return items;
}

void CtrlrLuaApiInspector::updateSuggestions()
{
    const juce::StringArray items = getSuggestions (classInput.getText().trim());

    if (items.isEmpty())
    {
        hideSuggestions();
        return;
    }

    suggestionList.setItems (items);
    suggestionList.setBounds (classInput.getX(), classInput.getBottom() + 1, juce::jmax (classInput.getWidth(), 220),
                              items.size() * CtrlrApiSuggestionList::rowHeight + 2);
    suggestionList.setVisible (true);
    suggestionList.toFront (false); // false: raise it without grabbing keyboard focus
}

void CtrlrLuaApiInspector::hideSuggestions()
{
    suggestionList.setVisible (false);
}

bool CtrlrLuaApiInspector::handleClassInputKey (const juce::KeyPress& key)
{
    if (!suggestionList.isVisible())
        return false; // normal typing, and Enter falls through to inspectClass

    if (key == juce::KeyPress::downKey)
    {
        suggestionList.moveSelection (1);
        return true;
    }
    if (key == juce::KeyPress::upKey)
    {
        suggestionList.moveSelection (-1);
        return true;
    }
    if (key == juce::KeyPress::returnKey || key == juce::KeyPress::tabKey)
    {
        acceptSuggestion (suggestionList.getSelectedRow());
        return true;
    }
    if (key == juce::KeyPress::escapeKey)
    {
        hideSuggestions();
        return true;
    }
    return false;
}

void CtrlrLuaApiInspector::acceptSuggestion (int row)
{
    if (!juce::isPositiveAndBelow (row, suggestionList.getNumItems()))
        return;

    const juce::String selectedClass = suggestionList.getItem (row);
    hideSuggestions();

    isAutoCompleting = true;
    classInput.setText (selectedClass, juce::dontSendNotification);
    isAutoCompleting = false;
    classInput.moveCaretToEnd();

    inspectClass (selectedClass);
}

void CtrlrLuaApiInspector::setFilterText (const juce::String& text)
{
    filterInput.setText (text, false);
    applyFilter();
}

// Lines that start with a blank are entries and are filtered; the others are titles and stay.
void CtrlrLuaApiInspector::applyFilter()
{
    const juce::String filterText = filterInput.getText().trim();

    if (filterText.isEmpty())
    {
        outputDisplay.setText (rawOutput, false);
        return;
    }

    juce::StringArray lines;
    lines.addLines (rawOutput);

    juce::String filteredResult;
    for (const auto& line : lines)
    {
        const bool isEntry = line.startsWithChar (' ') || line.startsWithChar ('\t');
        if (!isEntry || line.containsIgnoreCase (filterText))
            filteredResult << line << "\n";
    }

    outputDisplay.setText (filteredResult, false);
}

void CtrlrLuaApiInspector::listAllClasses()
{
    hideSuggestions();
    shownClass = {};

    juce::String out;
    out << classListTitle << "\n" << divider << "\n";
    for (const auto& name : classNamesCache)
        out << "    " << name << "\n";
    out << divider;

    rawOutput = out;
    applyFilter();
}

void CtrlrLuaApiInspector::inspectClass (const juce::String& name)
{
    if (name.isEmpty())
        return;

    hideSuggestions();
    const auto& db = CtrlrLuaApiLookup::getInstance();

    // A global such as panel or utils shows the class of its object.
    juce::String className = name;
    juce::String heading;
    if (!db.hasClass (className))
    {
        className = classOfGlobal (name);
        heading << name << " is an object of class " << className << "\n\n";
    }

    const ApiClass* apiClass = db.getClassInfo (className);
    if (apiClass == nullptr)
    {
        // Not a class luabind knows: the Built-In what() describes the value, if it is a Lua name.
        shownClass = {};
        if (!isLuaName (name))
            rawOutput = "Error: [" + name + "] is not a class or a Lua name.";
        else
        {
            juce::String script;
            script << "if type (what) ~= 'function' then return 'Error: what() is not defined in this panel.' end\n"
                   << "local ok, v = pcall (function () return " << name << " end)\n"
                   << "if not ok or v == nil then return 'Error: Global symbol [" << name << "] is nil or uninitialized.' end\n"
                   << "return what (v)";
            rawOutput = runLuaAndGetResult (script);
        }
        applyFilter();
        return;
    }

    shownClass = className;

    juce::String out;
    out.preallocateBytes (4096);
    out << heading << "Object type [" << apiClass->name << "]\n";
    if (!apiClass->bases.isEmpty())
        out << "Inherits from: " << apiClass->bases.joinIntoString (", ") << "\n";
    out << divider << "\n\n";

    if (!apiClass->constructor.empty())
    {
        out << "Constructor (call as " << apiClass->name << "(arguments)):\n";
        for (const auto& m : apiClass->constructor)
            out << formatMember ("Constructor", m);
        out << "\n";
    }

    out << "Static / Class Methods (call as " << apiClass->name << ".method()):\n";
    if (apiClass->staticMethods.empty())
        out << "    (None)\n";
    for (const auto& m : apiClass->staticMethods)
        out << formatMember ("Static", m);
    out << "\n";

    out << "Instance Methods (call as instance:method()):\n";
    if (apiClass->methods.empty())
        out << "    (None)\n";
    for (const auto& m : apiClass->methods)
        out << formatMember ("Instance", m);

    if (!apiClass->properties.empty())
    {
        out << "\nProperties (instance.name):\n";
        for (const auto& m : apiClass->properties)
            out << formatMember ("Property", m);
    }

    // The members of the bases, nearest first, as Lua finds them: a name a nearer class has
    // hides the same name further up.
    juce::StringArray seen;
    for (const auto* list : { &apiClass->methods, &apiClass->staticMethods, &apiClass->properties })
        for (const auto& m : *list)
            seen.addIfNotAlreadyThere (m.name);

    juce::StringArray chain (apiClass->bases);
    for (int level = 0; level < chain.size(); ++level)
    {
        const ApiClass* base = db.getClassInfo (chain[level]);
        if (base == nullptr)
            continue;
        for (const auto& next : base->bases)
            if (next != className)
                chain.addIfNotAlreadyThere (next);

        juce::String section;
        const std::pair<const char*, const std::vector<ApiMethod>*> lists[] = {
            { "Static", &base->staticMethods }, { "Instance", &base->methods }, { "Property", &base->properties }
        };
        juce::StringArray levelNames;
        for (const auto& [marker, list] : lists)
            for (const auto& m : *list)
                if (!seen.contains (m.name))
                {
                    section << formatMember (marker, m);
                    levelNames.addIfNotAlreadyThere (m.name);
                }
        seen.addArray (levelNames);

        if (section.isNotEmpty())
            out << "\nInherited from " << base->name << ":\n" << section;
    }

    out << "\n" << divider;
    rawOutput = out;
    applyFilter();
}
