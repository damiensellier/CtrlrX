#include "stdafx.h"
#include "CtrlrManager.h"
#include "CtrlrProperties.h"
#include "CtrlrPanel/CtrlrPanel.h"

void CtrlrManager::setEmbeddedDefaults()
{
	_DBG("CtrlrManager::setEmbeddedDefaults");

	/* first init the ApplicationProperties stuff */
	if (ctrlrPlayerInstanceTree.hasProperty(Ids::restricted))
	{
		ctrlrPlayerInstanceMode	= (CtrlrInstance)(int)ctrlrPlayerInstanceTree.getProperty(Ids::restricted);
	}
	else
	{
		ctrlrPlayerInstanceMode = InstanceSingle;
	}

	ctrlrProperties.reset(new CtrlrProperties (*this));

    #if JUCE_DEBUG // Added v5.6.34. Will show the debug log.
    // If we are in a Debug build, force logging ON
    setProperty (Ids::ctrlrLogToFile, true);
    #else
    // If we are in any other build (like Release), force logging OFF by default.
    setProperty (Ids::ctrlrLogToFile, false);
    #endif
    setProperty (Ids::ctrlrWarningInBootstrapState, false); // Added v5.6.32
	setProperty (Ids::ctrlrLuaDebug, false);
	setProperty (Ids::ctrlrVersionSeparator, "_");
	setProperty (Ids::ctrlrVersionCompressed, false);
	setProperty (Ids::ctrlrMidiMonInputBufferSize, 8192);
	setProperty (Ids::ctrlrMidiMonOutputBufferSize, 8192);
	setProperty (Ids::ctrlrLuaDisabled, false);
	setProperty (Ids::ctrlrOverwriteResources, true);
	if (JUCEApplication::isStandaloneApp()) // Added v5.6.35
	{
		setProperty (Ids::ctrlrAutoSave, true);
		setProperty (Ids::ctrlrAutoSaveInterval, 300);
	}
    // setProperty (Ids::ctrlrLogOptions, 32); // Updated v5.6.31
    setProperty (Ids::ctrlrLogOptions, 6014); // Added v5.6.31. 6014 shows everything by default with MIDI messages in Hex
    setProperty (Ids::ctrlrScrollbarThickness, 16.0f); // Added v5.6.31
    setProperty (Ids::ctrlrMenuBarHeight, 24); // Added v5.6.31
    setProperty (Ids::ctrlrTabBarDepth, 24); // Added v5.6.31
    setProperty (Ids::ctrlrPropertyLineheightBaseValue, 36); // Added v5.6.33.
    setProperty (Ids::ctrlrPropertyLineImprovedLegibility, false); // Added v5.6.34.
    setProperty (Ids::ctrlrPropertyLineHighlight, true);
    // setProperty (Ids::ctrlrUseEditorWrapper, (bool)ctrlrPlayerInstanceTree.hasProperty(Ids::ctrlrUseEditorWrapper) ? (bool)ctrlrPlayerInstanceTree.getProperty(Ids::ctrlrUseEditorWrapper) : true); // Removed v5.6.34. Conditions hard coded for the wrapper with Ableton Live on Windows
    setProperty (Ids::uiLuaConsoleInputRemoveAfterRun, true);
     
    // Added v5.6.31
    if (getInstanceMode() == InstanceSingle || getInstanceMode() == InstanceSingleRestricted) // Added v5.6.31. Force LnF V3 for Main & Child Windows if panel is Legacy
    {
        ValueTree ed = getInstanceTree().getChildWithName(Ids::uiPanelEditor);
        
        // Requires passing the lookAndFeel Version to the property ctrlrColourScheme from ctrlrLookAndFeel
        if (ed.getProperty(Ids::uiPanelLegacyMode) == "1"
            || ed.getProperty(Ids::uiPanelLookAndFeel) == "V3"
            || ed.getProperty(Ids::uiPanelLookAndFeel) == "V2"
            || ed.getProperty(Ids::uiPanelLookAndFeel) == "V1")
        {
            setProperty(Ids::ctrlrLegacyMode, "1");
            setProperty(Ids::ctrlrLookAndFeel, "V3");
        }
        else
        {
            setProperty(Ids::ctrlrLegacyMode, "0");
            setProperty(Ids::ctrlrLookAndFeel, "V4");
            
            // Requires passing the colourScheme to the property ctrlrColourScheme from uiPanelLookAndFeel
            if (ed.getProperty(Ids::uiPanelLookAndFeel) == "V4 Light")
            {
                setProperty(Ids::ctrlrColourScheme, "Light");
            }
            else if (ed.getProperty(Ids::uiPanelLookAndFeel) == "V4 Grey")
            {
                setProperty(Ids::ctrlrColourScheme, "Grey");
            }
            else if (ed.getProperty(Ids::uiPanelLookAndFeel) == "V4 Dark")
            {
                setProperty(Ids::ctrlrColourScheme, "Dark");
            }
            else if (ed.getProperty(Ids::uiPanelLookAndFeel) == "V4 Midnight")
            {
                setProperty(Ids::ctrlrColourScheme, "Midnight");
            }
            else if (ed.getProperty(Ids::uiPanelLookAndFeel) == "V4 JetBlack")
            {
                setProperty(Ids::ctrlrColourScheme, "JetBlack");
            }
            else if (ed.getProperty(Ids::uiPanelLookAndFeel) == "V4 YamDX")
            {
                setProperty(Ids::ctrlrColourScheme, "YamDX");
            }
            else if (ed.getProperty(Ids::uiPanelLookAndFeel) == "V4 AkAPC")
            {
                setProperty(Ids::ctrlrColourScheme, "AkAPC");
            }
            else if (ed.getProperty(Ids::uiPanelLookAndFeel) == "V4 AkMPC")
            {
                setProperty(Ids::ctrlrColourScheme, "AkMPC");
            }
            else if (ed.getProperty(Ids::uiPanelLookAndFeel) == "V4 LexiBlue")
            {
                setProperty(Ids::ctrlrColourScheme, "LexiBlue");
            }
            else if (ed.getProperty(Ids::uiPanelLookAndFeel) == "V4 KurzGreen")
            {
                setProperty(Ids::ctrlrColourScheme, "KurzGreen");
            }
            else if (ed.getProperty(Ids::uiPanelLookAndFeel) == "V4 KorGrey")
            {
                setProperty(Ids::ctrlrColourScheme, "KorGrey");
            }
            else if (ed.getProperty(Ids::uiPanelLookAndFeel) == "V4 KorGold")
            {
                setProperty(Ids::ctrlrColourScheme, "KorGold");
            }
            else if (ed.getProperty(Ids::uiPanelLookAndFeel) == "V4 ArturOrange")
            {
                setProperty(Ids::ctrlrColourScheme, "ArturOrange");
            }
            else if (ed.getProperty(Ids::uiPanelLookAndFeel) == "V4 AiraGreen")
            {
                setProperty(Ids::ctrlrColourScheme, "AiraGreen");
            }
        }
    }
}

Result CtrlrManager::initEmbeddedInstance()
{
	ctrlrNativeObject.reset(CtrlrNative::getNativeObject(*this));

	if (ctrlrNativeObject)
	{
		MemoryBlock defaultPanelData;

		if (ctrlrNativeObject->getDefaultPanel(defaultPanelData))
		{
			ctrlrPlayerInstanceTree = ValueTree::readFromGZIPData(defaultPanelData.getData(), defaultPanelData.getSize());

			if (ctrlrPlayerInstanceTree.isValid())
			{
				/* Set any defaults we need **/
				setEmbeddedDefaults();

				/* Look at the resources, see if
					we need to import them **/
				Result result = importInstanceResources(ctrlrNativeObject.get());

				if (result.wasOk())
				{
					/** We need to load the panel here
						but make sure the VST manager is
						done and that the restore state
						will give us only the program for
						the panel **/

					return (addInstancePanel());
				}
				else
				{
					return (result);
				}
			}
			else
			{
				return (Result::fail("InitEmbeddedInstance instance data is invalid"));
			}
		}
	}

	return (Result::fail("InitEmbeddedInstance failed to initialize the OS Native object"));
}

const String CtrlrManager::getInstanceNameForHost() const
{
	if (getInstanceMode() == InstanceSingle || getInstanceMode() == InstanceSingleRestricted)
	{
        #if JucePlugin_Build_AAX
            // This code runs ONLY when building for AAX.
            return (ctrlrPlayerInstanceTree.getProperty(Ids::name).toString());
        #else
            // This code runs for ALL other formats (VST, AU, Standalone).
            return (ctrlrPlayerInstanceTree.getProperty(Ids::name).toString() + " | " + ctrlrPlayerInstanceTree.getProperty(Ids::panelAuthorName).toString()); // Updated v5.6.34.
        #endif
	}
	else
	{
		return ("CtrlrX"); // Updated v5.6.34. Default Plugin Name
	}
}

const String CtrlrManager::getInstanceName() const
{
	if (isSingleInstance())
	{
		return (ctrlrPlayerInstanceTree.getProperty(Ids::name));
	}
	else
	{
		return ("CtrlrX");
	}
}

const bool CtrlrManager::isSingleInstance() const
{
	return (ctrlrPlayerInstanceMode == InstanceSingle || ctrlrPlayerInstanceMode == InstanceSingleRestricted);
}


Result CtrlrManager::importInstanceResources(CtrlrNative *native)
{
	// Updated v8.0.100. The marker is written by markInstanceResourcesImported(), once the panel
	// has loaded (after John Goodland's v8.73). It holds a fingerprint of the resources in this
	// binary, so a new build of the panel imports them again (John Goodland's v8.75). The marker
	// of an older build is empty: its first start imports once.
	MemoryBlock resourcesData;
	Result resourceFetch = native->getDefaultResources (resourcesData);

	if (resourceFetch.failed())
	{
		return (Result::fail("ImportInstanceResources getDefaultResources() failed"));
	}

	instanceResourcesFingerprint = SHA256 (resourcesData).toHexString();

	const File marker = getInstanceResourcesMarkerFile();
	if (marker != File() && marker.existsAsFile()
		&& marker.loadFileAsString().trim() == instanceResourcesFingerprint)
	{
		return (Result::ok());
	}

	ctrlrPlayerInstanceResources = ValueTree::readFromGZIPData(resourcesData.getData(), resourcesData.getSize());

	if (ctrlrPlayerInstanceResources.isValid())
	{
		return (Result::ok());
	}
	else
	{
		return (Result::fail("ImportInstanceResources got some data but couldn't understand it"));
	}
}

File CtrlrManager::getInstanceResourcesMarkerFile()
{
	if (getCtrlrProperties().getProperties().getUserSettings())
	{
		return (getCtrlrProperties().getProperties().getUserSettings()->getFile().getParentDirectory().getChildFile(".delete_me_to_reload_resources"));
	}

	return (File());
}

// The resources of this instance were imported: later starts of the same build don't import
// them again (and don't ask for the licence). Delete the marker to import them again.
void CtrlrManager::markInstanceResourcesImported()
{
	const File marker = getInstanceResourcesMarkerFile();

	if (marker == File() || instanceResourcesFingerprint.isEmpty())
		return;

	if (!marker.existsAsFile() || marker.loadFileAsString().trim() != instanceResourcesFingerprint)
		marker.replaceWithText (instanceResourcesFingerprint);
}

void CtrlrManager::restoreInstanceState(const ValueTree &instanceState)
{
	// Added v8.0.100. The panel is made after its licence question: keep the state until then.
	if (getActivePanel() == nullptr && instanceLicensePending)
	{
		pendingInstanceState = instanceState.createCopy();
		ctrlrManagerRestoring = false;
		return;
	}

	if (ctrlrEditor)
	{
		restoreEditorState();
	}

	getActivePanel()->setInstanceProperties (instanceState);
	getActivePanel()->setProgram (instanceState);

	ctrlrManagerRestoring = false;
}

CtrlrInstance CtrlrManager::getInstanceMode() const
{
	return (ctrlrPlayerInstanceMode);
}

XmlElement *CtrlrManager::saveState()
{
	if (getInstanceMode() == InstanceMulti)
	{
		for (int i=0; i<getNumPanels(); i++)
		{
			CtrlrPanel *panel = getPanel (i);

			if (panel != nullptr)
			{
				panel->generateCustomData();
				if (panel->hasChangedSinceSavePoint()) // Added v5.6.0
				{
					panel->setPanelDirty(true); // Updated v5.6.0
				}
			}
		}
		// Updated v8.0.100. A panel with external editing on is saved as Save writes it: the code
		// inline and the flag gone, so a project holds its code. The panel itself stays linked.
		ValueTree state = managerTree;
		for (int i=0; i<getNumPanels(); i++)
		{
			CtrlrPanel *panel = getPanel (i);
			const int index = panel != nullptr ? managerTree.indexOf (panel->getPanelTree()) : -1;

			if (index >= 0 && (bool)panel->getProperty (Ids::ctrlrLuaExternalEditorEnabled))
			{
				if (state == managerTree)
					state = managerTree.createCopy();
				state.removeChild (index, nullptr);
				state.addChild (panel->getPortablePanelTree(), index, nullptr);
			}
		}
		return (state.createXml().release());
	}
	else
	{
		if (getActivePanel())
		{
			ValueTree program = getActivePanel()->getProgram();
			restoreProperties (managerTree, program);
			restoreProperties (getActivePanel()->getPanelTree(), program, 0, "panelMidi");
			restoreProperties (getActivePanel()->getPanelTree(), program, 0, Ids::panelCustomData.toString());
			program.addChild (getActivePanel()->getCustomData(),-1,nullptr);
			return (program.createXml().release());
		}
		return (nullptr);
	}
}

ValueTree &CtrlrManager::getInstanceTree()
{
	return (ctrlrPlayerInstanceTree);
}

ValueTree &CtrlrManager::getInstanceResourcesTree()
{
	return (ctrlrPlayerInstanceResources);
}
