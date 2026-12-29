#include "stdafx.h"
#include "CtrlrLuaMethodManager.h"
#include "CtrlrManager/CtrlrManager.h"
#include "CtrlrLua/MethodEditor/CtrlrLuaMethodEditor.h"
#include "CtrlrLuaManager.h"
#include "CtrlrPanel/CtrlrPanel.h"
#include "CtrlrComponents/CtrlrCustomComponent.h"
#include "CtrlrLog.h"
#include "CtrlrLuaObjectWrapper.h"
#include "CtrlrWindowManagers/CtrlrManagerWindowManager.h"
#include "luabind/object.hpp" // added to check if method has a certain property in isMethodValid, which is used to disable methods that have thrown an error during execution. This is needed to prevent the same error from happening repeatedly and crashing Ctrlr.
// #include "luabind/types.hpp"

CtrlrLuaMethodManager::CtrlrLuaMethodManager(CtrlrLuaManager &_owner)
	: managerTree(Ids::luaManagerMethods),
		owner(_owner),
		methodTemplates("methods"),
		debug(false),
		emptyMethod(*this),
		currentMethodEditor(nullptr),
		utilityMethods(nullptr)
{
	XmlDocument methodsDocument(String(BinaryData::CtrlrLuaMethodTemplates_xml, BinaryData::CtrlrLuaMethodTemplates_xmlSize));

	std::unique_ptr<XmlElement> methodsXml(methodsDocument.getDocumentElement());

	if (methodsXml)
	{
		methodTemplates = XmlElement(*methodsXml);
		utilityMethods  = methodTemplates.getChildByName("utilityMethods");
	}

	managerTree.addListener(this);
}

CtrlrLuaMethodManager::~CtrlrLuaMethodManager()
{
	currentMethodEditor = nullptr;
	managerTree.removeListener (this);
}

CtrlrLuaManager &CtrlrLuaMethodManager::getOwner()
{
	return (owner);
}

int CtrlrLuaMethodManager::getNumUtilities()
{
	if (utilityMethods)
	{
		return (utilityMethods->getNumChildElements());
	}

	return (0);
}

String CtrlrLuaMethodManager::getUtilityCode(const int index)
{
	XmlElement *utilityXml = utilityMethods->getChildElement (index);

	if (utilityXml)
	{
		if (utilityXml->hasTagName("utility"))
        {
            if (utilityXml->hasAttribute("resource"))
            {
                int resourceSize;
                const char *resourceData = BinaryData::getNamedResource (utilityXml->getStringAttribute("resource").toUTF8(), resourceSize);
                return (String (CharPointer_UTF8(resourceData)));
            }
            else
            {
                return (utilityXml->getAllSubText());
            }
        }
	}

	return  ("-- No code for utility index "+String(index));
}

String CtrlrLuaMethodManager::getUtilityName(const int index)
{
	XmlElement *utilityXml = utilityMethods->getChildElement (index);

	if (utilityXml)
	{
		if (utilityXml->hasTagName ("utility"))
			return (utilityXml->getStringAttribute ("name", ""));
	}

	return ("UNKNOWN");
}

bool CtrlrLuaMethodManager::getUtilityAlwaysUpdate(const int index)
{
	XmlElement *utilityXml = utilityMethods->getChildElement (index);

	if (utilityXml)
	{
		if (utilityXml->hasTagName ("utility"))
			return (utilityXml->getBoolAttribute ("alwaysUpdate", false));
	}

	return (false);
}

String CtrlrLuaMethodManager::getUtilityDescription(const int index)
{
	XmlElement *utilityXml = utilityMethods->getChildElement (index);

	if (utilityXml)
	{
		if (utilityXml->hasTagName ("utility"))
			return (utilityXml->getStringAttribute ("description", ""));
	}

	return ("");
}

String CtrlrLuaMethodManager::getUtilityUuid(const int index)
{
	XmlElement *utilityXml = utilityMethods->getChildElement (index);

	if (utilityXml)
	{
		if (utilityXml->hasTagName ("utility"))
			return (utilityXml->getStringAttribute ("uuid", ""));
	}

	return ("");
}

bool CtrlrLuaMethodManager::isLuaDisabled()
{
	return ((bool)owner.getOwner().getCtrlrManagerOwner().getProperty (Ids::ctrlrLuaDisabled));
}

void CtrlrLuaMethodManager::restoreState (const ValueTree &savedState)
{
	for (int i=0; i<savedState.getNumChildren(); i++)
	{
		if (savedState.getChild(i).hasType (Ids::luaMethodGroup))
		{
			restoreGroup (savedState.getChild(i));
		}
	}

	for (int i=0; i<savedState.getNumChildren(); i++)
	{
		if (savedState.getChild(i).hasType (Ids::luaMethod))
		{
			restoreMethod (savedState.getChild(i));
		}

		if (savedState.getChild(i).hasType (Ids::luaMethodGroup))
		{
			restoreMethodsRecursivly (savedState.getChild(i));
		}
	}
}

void CtrlrLuaMethodManager::restoreGroup (const ValueTree &savedState, const Uuid parentUuid)
{
	addGroup (savedState.getProperty (Ids::name), parentUuid, Uuid(savedState.getProperty(Ids::uuid).toString()));

	/* let's be recursive */
	for (int i=0; i<savedState.getNumChildren(); i++)
	{
		if (savedState.getChild(i).hasType (Ids::luaMethodGroup))
		{
			restoreGroup (savedState.getChild(i), Uuid(savedState.getProperty(Ids::uuid).toString()));
		}

		if (savedState.getChild(i).hasType (Ids::luaMethod))
		{
			continue; //restoreMethod (savedState.getChild(i), parentUuid);
		}
	}
}

void CtrlrLuaMethodManager::removeGroup(ValueTree groupToRemove)
{
	ValueTree parent = groupToRemove.getParent();
	const File folder = owner.getWorkspaceFolderFor (groupToRemove);

#if 0 // Updated v8.0.100. removeMethod() takes the child out, so this skipped every second method, and the methods of the group's groups: they stayed defined
	for (int i=0; i<groupToRemove.getNumChildren(); i++)
	{
		ValueTree child = groupToRemove.getChild(i);
		if (child.isValid() && child.hasType(Ids::luaMethod))
		{
			removeMethod (child.getProperty(Ids::uuid).toString());
		}
	}
#endif
	Array<Uuid> toRemove;
	collectMethodUuids (groupToRemove, toRemove);

	for (const auto &uuid : toRemove)
	{
		removeMethod (uuid);
	}

	parent.removeChild (groupToRemove, nullptr);

	if (folder != File())
	{
		owner.removeEmptyWorkspaceFolders (folder, true);
	}
}

void CtrlrLuaMethodManager::collectMethodUuids (const ValueTree &parent, Array<Uuid> &out)
{
	for (int i=0; i<parent.getNumChildren(); i++)
	{
		const ValueTree child = parent.getChild(i);

		if (child.hasType (Ids::luaMethod))
			out.add (Uuid (child.getProperty (Ids::uuid).toString()));
		else if (child.hasType (Ids::luaMethodGroup))
			collectMethodUuids (child, out);
	}
}

void CtrlrLuaMethodManager::addGroup (const String &groupName, const Uuid parentUuid, const Uuid groupUuid)
{
	if (parentUuid.isNull())
	{
		managerTree.addChild (getDefaultGroupTree(groupName, groupUuid), -1, nullptr);
	}
	else
	{
		if (getGroupByUuid (parentUuid).isValid())
		{
			getGroupByUuid (parentUuid).addChild (getDefaultGroupTree(groupName, groupUuid), -1, nullptr);
		}
	}
	// Notify the panel about the modification
	owner.getOwner().luaManagerChanged();
}

void CtrlrLuaMethodManager::restoreMethod (const ValueTree &savedState, const Uuid parentUuid)
{
	if ((int)savedState.getProperty(Ids::luaMethodSource) == (int)CtrlrLuaMethod::codeInFile)
	{
		addMethodFromFile	(getGroupByUuid(parentUuid),
                                // File(savedState.getProperty(Ids::luaMethodSourcePath).toString()), // Updated v5.6.23+
								owner.getOwner().getLuaMethodSourceFile(&savedState),
								Uuid(savedState.getProperty(Ids::uuid).toString()));
	}
	else
	{
		addMethod			(getGroupByUuid(parentUuid),
								savedState.getProperty(Ids::luaMethodName),
								savedState.getProperty(Ids::luaMethodCode),
								savedState.getProperty(Ids::luaMethodLinkedProperty),
								savedState.getProperty(Ids::uuid).toString());
	}
}

void CtrlrLuaMethodManager::restoreMethodsRecursivly(const ValueTree &savedState, const Uuid parentUuid)
{
	for (int i=0; i<savedState.getNumChildren(); i++)
	{
		if (savedState.getChild(i).hasType(Ids::luaMethodGroup))
		{
			restoreMethodsRecursivly (savedState.getChild(i), parentUuid);
		}

		if (savedState.getChild(i).hasType(Ids::luaMethod))
		{
			restoreMethod (savedState.getChild(i), savedState.getProperty(Ids::uuid).toString());
		}
	}
}

void CtrlrLuaMethodManager::addMethod (ValueTree groupToAddTo, const String &methodName, const String &initialCode, const String &linkedToProperty, const Uuid methodUid, const bool forceIfAlreadyExists)
{
	ValueTree group;

	if (groupToAddTo.isValid())
		group = groupToAddTo;
	else
		group = managerTree;

	if (group.getChildWithProperty(Ids::uuid, methodUid.toString()).isValid() && forceIfAlreadyExists)
	{
		group.removeChild (group.getChildWithProperty(Ids::uuid, methodUid.toString()), nullptr);
	}

	group.addChild (getDefaultMethodTree (methodName, initialCode, linkedToProperty, methodUid), -1, nullptr);

	// Notify the panel about the modification
	owner.getOwner().luaManagerChanged();
}

void CtrlrLuaMethodManager::addMethodFromFile (ValueTree groupToAddTo, const File &fileToUse, const Uuid methodUid)
{
	if (groupToAddTo.isValid())
	{
		groupToAddTo.addChild (getDefaultMethodTree (fileToUse, methodUid), -1, nullptr);
	}
	else
	{
		managerTree.addChild (getDefaultMethodTree (fileToUse, methodUid), -1, nullptr);
	}

	// Notify the panel about the modification
	owner.getOwner().luaManagerChanged();
}

void CtrlrLuaMethodManager::valueTreeChildAdded (ValueTree& parentTree, ValueTree& child)
{
	if (child.hasType(Ids::luaMethod))
	{
		methods.add (new CtrlrLuaMethod (*this, child));
	}
}

void CtrlrLuaMethodManager::deleteMethod(const Uuid &methodUuid)
{
}

void CtrlrLuaMethodManager::valueTreeChildRemoved (ValueTree& parentTree, ValueTree& child, int)
{
    if (child.hasType(Ids::luaMethod))
    {
        methods.removeObject (getMethodByUuid(child.getProperty(Ids::uuid).toString()));
    }
}

void CtrlrLuaMethodManager::setEditedMethod(const Uuid &methodUuid)
{
	if (currentMethodEditor)
	{
		currentMethodEditor->setEditedMethod (methodUuid);
	}
}

void CtrlrLuaMethodManager::setEditedMethod(const String &methodName)
{
	if (currentMethodEditor)
	{
		if (getMethodByName (methodName))
		{
			currentMethodEditor->setEditedMethod (getMethodByName (methodName)->getUuid());
		}
	}
}

const String CtrlrLuaMethodManager::getMethodListForCombo()
{
	String ret;
	return (ret.upToLastOccurrenceOf (":", false, false));
}

void CtrlrLuaMethodManager::valueTreePropertyChanged (ValueTree &treeWhosePropertyHasChanged, const Identifier &property)
{
}

CtrlrLuaMethod *CtrlrLuaMethodManager::getMethodByName(const String &methodName)
{
	for (int i=0; i<methods.size(); i++)
	{
		if (methods[i]->getName() == methodName)
		{
			return (methods[i]);
		}
	}
	return (nullptr);
}

CtrlrLuaMethod *CtrlrLuaMethodManager::getMethodByUuid(const Uuid &methodUuid)
{
	for (int i=0; i<methods.size(); i++)
	{
		if (methods[i]->getUuid() == methodUuid)
		{
			return (methods[i]);
		}
	}

	return (nullptr);
}

ValueTree CtrlrLuaMethodManager::getGroupByUuid(const Uuid &groupUuid)
{
	if (managerTree.getChildWithProperty (Ids::uuid, groupUuid.toString()).isValid())
	{
		return (managerTree.getChildWithProperty (Ids::uuid, groupUuid.toString()));
	}
	else
	{
		for (int i=0; i<managerTree.getNumChildren(); i++)
		{
			if (managerTree.getChild(i).hasType(Ids::luaMethodGroup) && managerTree.getChild(i).getNumChildren() > 0)
			{
				ValueTree foundGroup = findGroupRecursive (managerTree.getChild(i), groupUuid);
				if (foundGroup.isValid())
				{
					return (foundGroup);
				}
			}
		}
	}

	return (ValueTree());
}

ValueTree CtrlrLuaMethodManager::findGroupRecursive(ValueTree treeToSearch, const Uuid &groupUuid)
{
	for (int i=0; i<treeToSearch.getNumChildren(); i++)
	{
		if (treeToSearch.getChild(i).hasType(Ids::luaMethodGroup))
		{
			if (treeToSearch.getChild(i).getProperty(Ids::uuid) == groupUuid.toString())
			{
				return (treeToSearch.getChild(i));
			}
			else
			{
				ValueTree t = findGroupRecursive(treeToSearch.getChild(i), groupUuid);
				if (t.isValid())
				{
					return (t);
				}
			}
		}
	}
	return (ValueTree());
}

const String CtrlrLuaMethodManager::cleanupMethod(XmlElement *methodElement, const String &methodName)
{
    String methodCode = "";
    String value;
    StringArray lines;

    if (methodElement->hasAttribute("resource"))
    {
        const String resourceName = methodElement->getStringAttribute ("resource");
        int resourceSize = 0;
        const char *resourceData = BinaryData::getNamedResource (resourceName.toUTF8(), resourceSize);

        if (resourceData && resourceSize > 0)
        {
            value = String (CharPointer_UTF8(resourceData));
        }
    }
    else
    {
        methodCode = methodElement->getAllSubText();
        lines.addTokens (methodCode, "\n", "");

        for (int i=0; i<lines.size(); i++)
        {
            value << lines[i].trim() << "\n";
        }
    }

	return (value.replace ("__method_name", methodName, false).trim());
}

const String CtrlrLuaMethodManager::getTemplateForProperty(const String &methodName, const String &propertyName)
{
	forEachXmlChildElement (methodTemplates, e)
	{
		if (e->hasTagName("luaMethod"))
		{
			String linkedNames = e->getStringAttribute("name");
			StringArray ar;
			ar.addTokens (linkedNames, ",", "\"\'");

			for (int i=0; i<ar.size(); i++)
			{
				if (ar[i] == propertyName)
				{
                    return (cleanupMethod (e, methodName));
				}
			}
		}
	}

	_ERR("CtrlrLuaMethodManager::getTemplateForProperty failed to find template for this method \""+methodName+"\" propertyName \""+propertyName+"\"");
	return ("");
}

namespace
{
// The index after a Lua long bracket ([[ ... ]], [=[ ... ]=]) that opens at s[i], or npos if none opens there.
size_t skipLongBracket (const std::string& s, size_t i)
{
    if (i >= s.size() || s[i] != '[')
        return std::string::npos;

    size_t j = i + 1;
    while (j < s.size() && s[j] == '=')
        ++j;
    if (j >= s.size() || s[j] != '[')
        return std::string::npos;

    const std::string close = "]" + std::string (j - i - 1, '=') + "]";
    const size_t end = s.find (close, j + 1);
    return end == std::string::npos ? s.size() : end + close.size();
}

// The index after the comment or string that starts at s[i], or i if none starts there.
size_t skipCommentOrString (const std::string& s, size_t i)
{
    if (s.compare (i, 2, "--") == 0)
    {
        const size_t afterLong = skipLongBracket (s, i + 2);
        if (afterLong != std::string::npos)
            return afterLong;
        const size_t eol = s.find ('\n', i);
        return eol == std::string::npos ? s.size() : eol + 1;
    }

    if (s[i] == '"' || s[i] == '\'')
    {
        size_t j = i + 1;
        while (j < s.size() && s[j] != s[i] && s[j] != '\n')
            j += (s[j] == '\\') ? 2 : 1;
        return std::min (j + 1, s.size());
    }

    const size_t afterLong = skipLongBracket (s, i);
    return afterLong != std::string::npos ? afterLong : i;
}

// The text between the parentheses of the first function in Lua code. False if the code has no
// function: a table or a value. Comments and strings before the function don't count.
bool getFirstFunctionParameters (const std::string& s, std::string& parameters)
{
    auto isWordChar = [] (char c) { return std::isalnum ((unsigned char) c) || c == '_'; };

    for (size_t i = 0; i < s.size();)
    {
        const size_t skipped = skipCommentOrString (s, i);
        if (skipped != i)
        {
            i = skipped;
            continue;
        }

        if (!isWordChar (s[i]))
        {
            ++i;
            continue;
        }

        size_t j = i;
        while (j < s.size() && isWordChar (s[j]))
            ++j;

        if (s.compare (i, j - i, "function") == 0)
        {
            const size_t open = s.find ('(', j);
            if (open == std::string::npos)
                return false;

            size_t close = open + 1;
            while (close < s.size() && s[close] != ')')
            {
                const size_t next = skipCommentOrString (s, close);
                close = next != close ? next : close + 1;
            }
            parameters = s.substr (open + 1, close - open - 1);
            return true;
        }
        i = j;
    }
    return false;
}

// [C] callback of a modulator, [E] mouse event or [U] user method, from the parameter list.
// The method templates name the parameter types in comments: --[[ CtrlrModulator --]] mod.
String getMethodKindTag (const std::string& parameters)
{
    StringArray types;
    std::string names;
    for (size_t i = 0; i < parameters.size();)
    {
        const size_t skipped = skipCommentOrString (parameters, i);
        if (skipped != i)
        {
            types.add (String (parameters.substr (i, skipped - i)).removeCharacters ("-[]=").trim());
            i = skipped;
        }
        else
        {
            names += parameters[i++];
        }
    }

    StringArray nameList;
    nameList.addTokens (String (names), ",", "");
    nameList.trim();

    if (types.contains ("CtrlrModulator") || nameList.contains ("source"))
        return "[C] ";
    if (types.contains ("MouseEvent") || nameList.contains ("event"))
        return "[E] ";
    return "[U] ";
}
} // namespace

// Updated v8.0.100 For the property editor's method combo: tables left out, each name tagged with
// its kind ([C] callback, [E] mouse event, [S] built-in utility, [U] user), sorted. Idea and tags
// by John Goodland; the kind is read from the parameter names, not from words anywhere in the code.
const StringArray CtrlrLuaMethodManager::getMethodList()
{
    StringArray ret;
    StringArray utilities;
    for (int i = 0; i < getNumUtilities(); i++)
        utilities.add (getUtilityName (i));

    for (int i=0; i<methods.size(); i++)
    {
        if (methods[i] == nullptr)
            continue;

        const String name = methods[i]->getName();
        std::string parameters;
        if (!getFirstFunctionParameters (methods[i]->getCode().toStdString(), parameters))
            continue;

        ret.add ((utilities.contains (name) ? String ("[S] ") : getMethodKindTag (parameters)) + name);
    }

    ret.sortNatural();
    return (ret);
}

const StringArray CtrlrLuaMethodManager::getTemplateList()
{
	StringArray ret;
	ret.add(COMBO_NONE_ITEM);
	forEachXmlChildElement (methodTemplates, el)
	{
		if (el->hasTagName(Ids::luaMethod.toString()))
		{
			ret.add (el->getStringAttribute ("name", ""));
		}
	}

	return (ret);
}

const String CtrlrLuaMethodManager::getDefaultMethodCode(const String &methodName, const String &linkedToProperty)
{
	if (linkedToProperty.isEmpty() || linkedToProperty == COMBO_NONE_ITEM)
	{
        return ("function " + methodName + "()\n"
				"\t-- Safety Check: Prevents methods firing during boot, DAW load, or preset changes.\n"
                "\t-- Combines panel:getBootstrapState() panel:getRestoreState()  panel:getProgramState().\n"
                "\t-- (Optionally delete this line if this function must run during initialization)\n"
				"\tif panel:isLoading() then return end\n\n"
                "end");
	}
	else
	{
		return (getTemplateForProperty(methodName, linkedToProperty));
	}
}

ValueTree CtrlrLuaMethodManager::getDefaultMethodTree(const String &methodName, const String &methodCode, const String &methodProperty, const Uuid methodUuid)
{
	ValueTree methodTree (Ids::luaMethod);
	methodTree.setProperty (Ids::luaMethodName, methodName, nullptr);

	if (methodCode.isEmpty())
		methodTree.setProperty (Ids::luaMethodCode, getDefaultMethodCode(methodName, methodProperty), nullptr);
	else
		methodTree.setProperty (Ids::luaMethodCode, methodCode, nullptr);

	methodTree.setProperty (Ids::luaMethodLinkedProperty, methodProperty, nullptr);
	methodTree.setProperty (Ids::luaMethodSource, (int)CtrlrLuaMethod::codeInProperty, nullptr);
	methodTree.setProperty (Ids::uuid, methodUuid.isNull() ? Uuid().toString() : methodUuid.toString(), nullptr);
	return (methodTree);
}

ValueTree CtrlrLuaMethodManager::getDefaultMethodTree(const File &methodFileSource, const Uuid methodUuid)
{
	ValueTree methodTree (Ids::luaMethod);
	methodTree.setProperty (Ids::luaMethodName, methodFileSource.getFileNameWithoutExtension(), nullptr);

	File panelLuaDir = getOwner().getOwner().getPanelLuaDir();
	if (panelLuaDir.exists() && panelLuaDir.isDirectory() && methodFileSource.isAChildOf(panelLuaDir))
	{	// Try and get realtive path
		methodTree.setProperty(Ids::luaMethodSourcePath, methodFileSource.getRelativePathFrom(panelLuaDir), nullptr);
	}
	else
	{
		methodTree.setProperty(Ids::luaMethodSourcePath, methodFileSource.getFullPathName(), nullptr);
	}
	methodTree.setProperty (Ids::luaMethodSource, (int)CtrlrLuaMethod::codeInFile, nullptr);
	methodTree.setProperty (Ids::uuid, methodUuid.isNull() ? Uuid().toString() : methodUuid.toString(), nullptr);
	return (methodTree);
}

ValueTree CtrlrLuaMethodManager::getDefaultGroupTree(const String &groupName, const Uuid groupUid)
{
	ValueTree group(Ids::luaMethodGroup);
	group.setProperty (Ids::name, groupName, nullptr);
	if (groupUid.isNull())
	{
		group.setProperty (Ids::uuid, Uuid().toString(), nullptr);
	}
	else
	{
		group.setProperty (Ids::uuid, groupUid.toString(), nullptr);
	}

	return (group);
}

bool CtrlrLuaMethodManager::isValidMethodName(const String &methodName)
{
	if (methodName.isEmpty())		// containsOnly() below is true for an empty name
	{
		return (false);
	}

	if (methodName.indexOfAnyOf ("0123456789", 0, false) == 0)
	{
		jassertfalse;			// functions cant start with numbers
		return (false);
	}

	if (!methodName.containsOnly ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_"))
	{
		jassertfalse;			// functions can contain only numbers letter and underscores
		return (false);
	}

	return (true);
}

// True for the top-level "Built-In" group that wrapUtilities() fills, and for anything inside it.
// A user group of that name further down the tree is an ordinary group.
bool CtrlrLuaMethodManager::isInBuiltInGroup(ValueTree node)
{
	for (; node.isValid(); node = node.getParent())
	{
		if (node.hasType(Ids::luaMethodGroup) && node.getParent().hasType(Ids::luaManagerMethods))
			return (node.getProperty(Ids::name).toString() == "Built-In");
	}

	return (false);
}

void CtrlrLuaMethodManager::setMethodEditor(CtrlrLuaMethodEditor *_currentMethodEditor)
{
	currentMethodEditor = _currentMethodEditor;
}

CtrlrLuaMethodEditor *CtrlrLuaMethodManager::getMethodEditor()
{
	return (currentMethodEditor.get());
}

void CtrlrLuaMethodManager::removeMethod (const Uuid methodUuid)
{
	CtrlrLuaMethod *method = getMethodByUuid(methodUuid);
	if (method)
	{
		ValueTree child  = method->getMethodTree();
		ValueTree parent = child.getParent();
		const File workspaceFile = owner.isWorkspaceLink (child) ? method->getSourceFile() : File(); // Added v8.0.100. External editing: the file goes too

		if (currentMethodEditor != nullptr) // Added v8.0.100. Every path closes the method's tab (Remove group left it open, without a method)
		{
			currentMethodEditor->getMethodEditArea()->closeTabWithMethod (child);
		}

        method->remove();
		parent.removeChild (child, nullptr);

		methods.removeObject (method);

		if (workspaceFile != File())
		{
			owner.deleteWorkspaceFile (workspaceFile);
		}
	}
}

const int CtrlrLuaMethodManager::getNumMethods()
{
	return (methods.size());
}

CtrlrLuaMethod *CtrlrLuaMethodManager::getMethodByIndex(const int index)
{
	return (methods[index]);
}

ValueTree CtrlrLuaMethodManager::getGroupByName(const String &groupName)
{
	for (int i=0; i<getManagerTree().getNumChildren(); i++)
	{
		if (getManagerTree().getChild(i).hasType(Ids::luaMethodGroup) && groupName == getManagerTree().getChild(i).getProperty(Ids::name).toString())
		{
			return (getManagerTree().getChild(i));
		}
	}

	return (ValueTree());
}

const bool CtrlrLuaMethodManager::attachDefaultGroups()
{
    bool ret = false;

    if (!getGroupByName("Built-In").isValid())
	{
		addGroup ("Built-In", Uuid::null(), Uuid());
		ret = true;
	}

	return (ret);
}

void CtrlrLuaMethodManager::wrapUtilities()
{
	if (getNumUtilities() > 0)
	{
	    attachDefaultGroups();

		for (int i=0; i<getNumUtilities(); i++)
		{
			addMethod (getGroupByName("Built-In"), getUtilityName(i), getUtilityCode(i).trim(), "", getUtilityUuid(i), getUtilityAlwaysUpdate(i));
		}
	}
}

bool CtrlrLuaMethodManager::isMethodValid(CtrlrLuaMethod *o) // Updated 5.6.36. Thanks to @dnaldoog. SEE : https://github.com/damiensellier/CtrlrX/pull/277
{
	if (o == nullptr)
	{
		return false;
	}
	
	// Global Thread Safety Guard: Immediately decline execution if the application or
	// UI engine Message Manager is in a state of teardown or exit processing.
	if (juce::MessageManager::getInstanceWithoutCreating() == nullptr ||
		juce::MessageManager::getInstance()->hasStopMessageBeenSent())
	{
		return false;
	}
	
	try
	{
		// Check structural flag validity cleanly
		if (!o->isValid())
		{
			return false;
		}
		
		// Safety intercept: Ensure the wrapped luaObject tracking wrapper exists
		if (&(o->getObject()) == nullptr)
		{
			return false;
		}
	}
	catch (...)
	{
		// Quietly swallow the structural exception if 'o' is a wild/dangling pointer
		return false;
	}
	
	lua_State* L = owner.getLuaState();
	if (!L) return false;
	
	try
	{
		luabind::object methodObj = o->getObject().getLuabindObject();
		if (methodObj && luabind::type(methodObj) == LUA_TFUNCTION)
		{
			return true;
		}
	}
	catch (...) {}
	
	return false;
}
