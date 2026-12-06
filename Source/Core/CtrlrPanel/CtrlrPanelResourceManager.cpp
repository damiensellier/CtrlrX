#include "stdafx.h"
#include "stdafx_luabind.h"
#include "CtrlrPanelResourceManager.h"
#include "CtrlrPanelResource.h"
#include "CtrlrMacros.h"
#include "CtrlrProcessor.h"
#include "CtrlrPanel.h"
#include "CtrlrUtilities.h"
#include "CtrlrLog.h"
#include "CtrlrInlineUtilitiesGUI.h"

/** Resource Manager class implementation

*/

CtrlrPanelResourceManager::CtrlrPanelResourceManager(CtrlrPanel &_owner)
	: owner(_owner), lastLoadedResource(nullptr), managerTree(Ids::panelResources)
{
}

CtrlrPanelResourceManager::~CtrlrPanelResourceManager()
{
}

void CtrlrPanelResourceManager::panelUIDChanged()
{
	initManager();
}

void CtrlrPanelResourceManager::restoreSavedState (const ValueTree &savedState)
{
	for (int i=0; i<savedState.getNumChildren(); i++)
	{
		if (savedState.getChild(i).hasType(Ids::resource))
		{
			CtrlrPanelResource *res = getResource(savedState.getChild(i).getProperty(Ids::resourceName).toString());
			if (res)
			{
				res->setProperty (Ids::resourceSourceFile, savedState.getChild(i).getProperty(Ids::resourceSourceFile));
			}
		}
	}
}

void CtrlrPanelResourceManager::initManager()
{
	{
		resources.clear();
		resourceHashCodes.clear();
		lastLoadedResource = nullptr;
	}

	const File newResourcesDirectory = owner.getPanelDirectory();

	if (newResourcesDirectory != resourcesDirectory && resourcesDirectory != File())
	{
		if (resourcesDirectory.getNumberOfChildFiles (File::findFiles) == 0)
		{
			if (resourcesDirectory.getNumberOfChildFiles (File::findDirectories) == 0) // Added v8.0.100. Kept when it holds the scripts folder of external editing
			{
				resourcesDirectory.deleteRecursively();
			}
		}
		else
		{
			// Blocking (SURE). Not reached today: initManager() runs only in the constructor, before
			// resourcesDirectory is set.
			if (SURE("The resource directory has changed, do you want to delete the old one?",nullptr))
			{
				resourcesDirectory.deleteRecursively ();
			}
		}
	}

	resourcesDirectory = newResourcesDirectory;

	if (!resourcesDirectory.isDirectory())
	{
		// Another process can create the folder, or its parent, between isDirectory() and
		// createDirectory(): two plugin instances, or parallel tests, that load panels with
		// the same panelUID. JUCE then fails with "already exists". Try once more, and
		// accept a folder that exists now.
		if (!resourcesDirectory.createDirectory() // Updated v5.6.37. Folder race between processes
			&& !resourcesDirectory.createDirectory()
			&& !resourcesDirectory.isDirectory())
		{
			_ERR("CtrlrResourceManager::ctor failed to create resources directory");
			resourcesDirectory = File();
		}
	}
	else
	{
		Array <File> resourceFiles;
		resourcesDirectory.findChildFiles (resourceFiles, File::findFiles, false);
		for (int i=0; i<resourceFiles.size(); i++)
		{
			addResource (resourceFiles[i]);
		}
	}
}

void CtrlrPanelResourceManager::checkMissingResources(ValueTree& panelResourcesTree)
{	// Check missing resources from ValueTree
	ValueTree currentResource;
	String resourceName;
	for (int i = 0; i<panelResourcesTree.getNumChildren(); i++)
	{
		currentResource = panelResourcesTree.getChild(i);
		if (currentResource.hasType(Ids::resource))
		{
			resourceName = currentResource.getProperty(Ids::resourceName).toString();
			CtrlrPanelResource *res = getResource(resourceName);
			if (!res)
			{	// Resource not find in resources directory => try and load it from the source file
				String resourceSourcePath = currentResource.getProperty(Ids::resourceSourceFile);
				File resourceFile;
				if (File::isAbsolutePath(resourceSourcePath))
				{
					resourceFile = File(resourceSourcePath);
				}
				else
				{
					resourceFile = owner.getPanelResourcesDir().getChildFile(resourceSourcePath);
				}
				if (resourceFile.existsAsFile())
				{
					addResource(resourceFile, resourceName);
				}
			}
		}
	}
}

int CtrlrPanelResourceManager::getNumResources()
{
	return (resources.size());
}

CtrlrPanelResource *CtrlrPanelResourceManager::getResource (const int resourceIndex)
{
	return (resources[resourceIndex]);
}

CtrlrPanelResource *CtrlrPanelResourceManager::getResource (const String &resourceName)
{
	if (lastLoadedResource.get() && !lastLoadedResource.wasObjectDeleted())
		if (lastLoadedResource->getName() == resourceName)
			return (lastLoadedResource);

	for (int i=0; i<resources.size(); i++)
	{
		if (resources[i]->getName() == resourceName)
		{
			lastLoadedResource = resources[i];
			return (resources[i]);
		}
	}
	return (0);
}

const Image CtrlrPanelResourceManager::getResourceAsImage (const String &resourceName)
{
	return (getResourceAsImage (resourceName, 0, 0));
}

// Added v8.0.100. An SVG resource is drawn into an image of the given size (0: the drawing's own
// size); asImage() can't decode SVG and gave an invalid image. After John Goodland's v8.51.
const Image CtrlrPanelResourceManager::getResourceAsImage (const String &resourceName, const int targetWidth, const int targetHeight)
{
	if (std::unique_ptr<Drawable> svg = getResourceAsDrawable (resourceName))
	{
		const int w = (targetWidth > 0) ? targetWidth : jmax (1, svg->getWidth());
		const int h = (targetHeight > 0) ? targetHeight : jmax (1, svg->getHeight());

		Image rasterizedSvg (Image::ARGB, w, h, true);
		Graphics g (rasterizedSvg);
		svg->drawWithin (g, Rectangle<float> (0.0f, 0.0f, (float)w, (float)h), RectanglePlacement::stretchToFit, 1.0f);
		return (rasterizedSvg);
	}

	CtrlrPanelResource *res = getResource (resourceName);
	if (res != 0)
	{
		return (res->asImage());
	}

	return (Image());
}

// The drawing of an .svg resource, or nullptr for any other resource.
std::unique_ptr<Drawable> CtrlrPanelResourceManager::getResourceAsDrawable (const String &resourceName)
{
	CtrlrPanelResource *res = getResource (resourceName);
	if (res == nullptr || !res->getFile().hasFileExtension ("svg"))
		return (nullptr);

	std::unique_ptr<const XmlElement> xml (res->asXml()); // asXml() hands over the element
	if (xml == nullptr)
		return (nullptr);

	return (Drawable::createFromSVG (*xml));
}

const Font CtrlrPanelResourceManager::getResourceAsFont (const String &resourceName)
{
    CtrlrPanelResource *res = getResource (resourceName);
	if (res != 0)
	{
		return (res->asFont());
	}

	return (Font());
}

void CtrlrPanelResourceManager::reloadComboContents (ComboBox &comboToUpdate)
{
	const String lastSelected	= comboToUpdate.getText();
	int newSelectedId			= -1;
	int i=0;

	comboToUpdate.clear();

	for (i=0; i<resources.size(); i++)
	{
		comboToUpdate.addItem (resources[i]->getName(), i+1);
		if (lastSelected == resources[i]->getName())
		{
			newSelectedId = i+1;
		}
	}

	comboToUpdate.addItem (COMBO_NONE_ITEM, i+1);

	comboToUpdate.setSelectedId (newSelectedId, dontSendNotification);
}

CtrlrPanel &CtrlrPanelResourceManager::getOwner()
{
	return (owner);
}

int CtrlrPanelResourceManager::getHashCode (const String &resourceName, const bool preloadResource)
{
	CtrlrPanelResource *r = getResource(resourceName);

	if (r)
	{
		if (preloadResource)
			r->load();

		return (r->getHashCode());
	}

	return (-1);
}

int CtrlrPanelResourceManager::getResourceIndex (const String &resourceName)
{
	for (int i=0; i<resources.size(); i++)
	{
		if (resources[i]->getName() == resourceName)
			return (i);
	}
	return (-1);
}

bool CtrlrPanelResourceManager::resourceExists(const File &resourceFile)
{
	if (getResource (resourceFile.getFileNameWithoutExtension()))
	{
		return (true);
	}

	return (false);
}

Result CtrlrPanelResourceManager::importResource (const ValueTree &resourceTree) // Updated v5.6.36. Thanks to @dnaldoog
{
	String resourceName = resourceTree.getProperty(Ids::resourceName).toString();

	// Perf (backported from 8.7.8): the embedded payload is byte-identical to the file already
	// on disk. Resolve the destination BEFORE the in-memory registry check and BEFORE decoding:
	// when it exists at the expected size there is nothing to decode or write, so just register
	// the on-disk file (or do nothing if it is already registered).
	{
		File pathProbe = File::getCurrentWorkingDirectory()
			.getChildFile(resourceTree.getProperty(Ids::resourceFile).toString());
		File cachedDest = resourcesDirectory.getChildFile(pathProbe.getFileName());
		const int64 expectedSize = resourceTree.getProperty(Ids::resourceSize).toString().getLargeIntValue();
		const bool exists = cachedDest.existsAsFile();
		const int64 diskSize = exists ? cachedDest.getSize() : (int64) -1;
		const bool memNull = (getResource(resourceName) == nullptr);
		const bool hit = exists && diskSize > 0 && (expectedSize <= 0 || diskSize == expectedSize);

		if (hit)
		{
			if (memNull)
			{
				Result added = addResource(cachedDest, resourceTree.getProperty(Ids::resourceName));
				if (!added.wasOk())
					return added;
			}

			// Updated v8.0.100. The same size is not the same content: a hit also needs the same
			// content hash. The resource's hash is the hash of the base64 text the panel embeds
			// (computeContentHash(), cut to an int), so no decode is needed. Different content goes
			// on to the rewrite below.
			const String incomingData = resourceTree.getProperty(Ids::resourceData).toString();
			CtrlrPanelResource *cached = getResource(resourceName);

			if (cached == nullptr || incomingData.isEmpty()
				|| (int) incomingData.hashCode64() == (int) cached->getHashCode())
				return Result::ok();
		}
	}
	
	// _DBG("importResource: [" + resourceName + "] exists="
	//      + String(getResource(resourceName) != nullptr ? "YES" : "NO")
	//      + " resourcesDir=" + resourcesDirectory.getFullPathName()
	//      + " numResources=" + String(resources.size()));
	
	if (getResource(resourceName))
	{
		if ((bool)owner.getCtrlrManagerOwner().getProperty(Ids::ctrlrOverwriteResources) == false)
			return Result::fail("ImportResource resource: " + resourceName
								+ " failed, a resource with this name already exists");
		
		// Decode incoming data first so we can hash-compare
		MemoryBlock resourceData;
		if (! resourceData.fromBase64Encoding(resourceTree.getProperty(Ids::resourceData).toString()))
			return Result::fail("ImportResource resource: " + resourceName
								+ " failed to decode base64 encoded data");
		
		// Only overwrite if content has actually changed
		// int64 incomingHash = (int64) resourceTree.getProperty(Ids::resourceHash);
		// The stored resourceHash can be old (reloadFromSourceFile() stores a path and time hash):
		// hash the embedded text, as the check above.
		int64 incomingHash = (int) resourceTree.getProperty(Ids::resourceData).toString().hashCode64();
		int64 cachedHash   = getResource(resourceName)->getHashCode();
		_DBG("importResource: [" + resourceName + "] incomingHash=" + String(incomingHash)
			 + " cachedHash=" + String(cachedHash));
		
		if (incomingHash != 0 && cachedHash != 0 && incomingHash == cachedHash)
		{
			_DBG("importResource: [" + resourceName + "] hash match, skipping overwrite");
			return Result::ok();
		}
		_DBG("importResource: [" + resourceName + "] hash changed, overwriting");
		
		File resourceTempFile = File::getCurrentWorkingDirectory()
		.getChildFile(resourceTree.getProperty(Ids::resourceFile).toString());
		File resourceDest = resourcesDirectory.getChildFile(resourceTempFile.getFileName());
		
		if (! resourceDest.exists())
			resourceDest.create();
		
		if (! resourceDest.replaceWithData(resourceData.getData(), (int)resourceData.getSize()))
			return Result::fail("ImportResource can't replace file contents with new data, resource: "
								+ resourceDest.getFullPathName());
		
		// The loaded resource read the old file: its data, size and hash (the image cache key).
		if (getResource(resourceName)->getFile() == resourceDest)
			getResource(resourceName)->dataFileChanged();

		_DBG("importResource: [" + resourceName + "] overwritten on disk OK: "
			 + resourceDest.getFullPathName());
		return Result::ok();
	}
	else
	{
		// Fresh import — resource not on disk yet
		File resourceTempFile = File::getCurrentWorkingDirectory()
		.getChildFile(resourceTree.getProperty(Ids::resourceFile).toString());
		File resourceDest = resourcesDirectory.getChildFile(resourceTempFile.getFileName());
		
		if (! resourcesDirectory.isDirectory())
			return Result::fail("Import resource failed, the path specified as the resource directory is not one: "
								+ resourcesDirectory.getFullPathName());
		
		MemoryBlock resourceData;
		if (! resourceData.fromBase64Encoding(resourceTree.getProperty(Ids::resourceData).toString()))
		{
			resourceDest.deleteFile();
			return Result::fail("ImportResource resource: " + resourceName
								+ " failed to decode base64 encoded data");
		}
		
		if (! resourceDest.exists())
			resourceDest.create();
		
		if (! resourceDest.replaceWithData(resourceData.getData(), (int)resourceData.getSize()))
			return Result::fail("ImportResource can't replace file contents with new data, resource: "
								+ resourceDest.getFullPathName());
		
		_DBG("importResource: [" + resourceName + "] fresh import OK: "
			 + resourceDest.getFullPathName());
		
		addResource (resourceDest, resourceTree.getProperty(Ids::resourceName));
		return Result::ok();
	}
}

Result CtrlrPanelResourceManager::addResource (const File &source, const String &name)
{
	if ((bool)owner.getCtrlrManagerOwner().getProperty(Ids::ctrlrOverwriteResources) == false)
	{
		if (getResource (source.getFileNameWithoutExtension()))
		{
			return (Result::fail("This resource already exists"));
		}
	}

	File resourceDest = resourcesDirectory.getChildFile(source.getFileName());

	if (resourcesDirectory.isDirectory())
	{
		// Perf (backported from 8.7.8): importResource() can now hand us the already-on-disk
		// destination file as the source. Copying a file onto itself truncates it, so skip.
		if (source != resourceDest)
			source.copyFileTo (resourceDest);
	}
	else
	{
		return (Result::fail("Can't copy resource to resources directory:"+resourcesDirectory.getFullPathName()));
	}

	{
		CtrlrPanelResource *newResource = new CtrlrPanelResource (*this, resourceDest, source, name);

		resources.add (newResource);
		resourceHashCodes.add (newResource->getHashCode());
		managerTree.addChild (newResource->getResourceTree(), -1, nullptr);
	}

	// Notify the panel about the modification
	owner.panelResourcesChanged();

	return (Result::ok());
}

Result CtrlrPanelResourceManager::removeResource(CtrlrPanelResource *resourceToRemove)
{
	return (removeResource (resources.indexOf(resourceToRemove)));
}

Result CtrlrPanelResourceManager::removeResource (const int resourceIndex)
{
	CtrlrPanelResource *res = resources[resourceIndex];

	if (res)
	{
		resourceHashCodes.removeAllInstancesOf (resources[resourceIndex]->getHashCode());
		if (!resources[resourceIndex]->getFile().deleteFile())
		{
			return (Result::fail("Removing resource partialy failed, can't delete resource file:"+resources[resourceIndex]->getFile().getFullPathName()));
		}

		managerTree.removeChild (resources[resourceIndex]->getResourceTree(),nullptr);
		resources.remove (resourceIndex, true);
		// Notify the panel about the modification
		owner.panelResourcesChanged();
		return (Result::ok());
	}
	else
	{
		return (Result::fail("Unable to remove result with index:"+STR(resourceIndex)));
	}
}

Result CtrlrPanelResourceManager::removeResourceRange (const int resourceIndexStart, const int numberOfResourcesToRemove)
{
	for (int i=resourceIndexStart; i<resourceIndexStart+numberOfResourcesToRemove; i++)
	{
		if (resources[i])
		{
			Result ret = removeResource (i);

			if (!ret.wasOk())
			{
				return (ret);
			}
		}
	}

	return (Result::ok());
}

void CtrlrPanelResourceManager::wrapForLua(lua_State *L)
{
	using namespace luabind;

	module(L)
    [
		class_<CtrlrPanelResource>("CtrlrPanelResource")
			.def("asImage", &CtrlrPanelResource::asImage)
			.def("asText", &CtrlrPanelResource::asText)
			.def("asFont", &CtrlrPanelResource::asFont)
			.def("asXml", &CtrlrPanelResource::asXml)
			.def("asAudioFormat", &CtrlrPanelResource::asAudioFormat)
			.def("asData", &CtrlrPanelResource::asData)
			.def("getName", &CtrlrPanelResource::getName)
			.def("getSize", (double (CtrlrPanelResource::*)() )&CtrlrPanelResource::getSize) // Updated v5.5.35. Uncommented for : https://github.com/damiensellier/CtrlrX/issues/192
			.def("getSizeDouble", &CtrlrPanelResource::getSizeDouble) // Added v5.6.34.
			.def("getHashCode", &CtrlrPanelResource::getHashCode)
			.def("load", &CtrlrPanelResource::load)
			.def("loadIfNeeded", &CtrlrPanelResource::loadIfNeeded)
			.def("getType", &CtrlrPanelResource::getType)
			.def("getTypeDescription", &CtrlrPanelResource::getTypeDescription)
			.def("getFile", &CtrlrPanelResource::getFile)
			.def("createInputStream", &CtrlrPanelResource::createInputStream) // Added v5.6.34. gzip support
			.def("asGzipText", &CtrlrPanelResource::asGzipText) //  Added v5.6.34. gzip support
		,
		class_<CtrlrPanelResourceManager>("CtrlrPanelResourceManager")
			.def("getResource", (CtrlrPanelResource * (CtrlrPanelResourceManager::*)(const int)) & CtrlrPanelResourceManager::getResource, dependency(result, _1))
			.def("getResource", (CtrlrPanelResource * (CtrlrPanelResourceManager::*)(const String&)) & CtrlrPanelResourceManager::getResource, dependency(result, _1))
			//.def("getResource", (CtrlrPanelResource *(CtrlrPanelResourceManager::*)(const int))&CtrlrPanelResourceManager::getResource)
			//.def("getResource", (CtrlrPanelResource *(CtrlrPanelResourceManager::*)(const String &))&CtrlrPanelResourceManager::getResource)
			.def("getNumResources", &CtrlrPanelResourceManager::getNumResources)
			.def("getResourceIndex", &CtrlrPanelResourceManager::getResourceIndex)
			.def("getResourceAsImage", (const Image (CtrlrPanelResourceManager::*)(const String &)) &CtrlrPanelResourceManager::getResourceAsImage)
			.def("getResourceAsImage", (const Image (CtrlrPanelResourceManager::*)(const String &, const int, const int)) &CtrlrPanelResourceManager::getResourceAsImage) // Added v8.0.100. The size of an SVG resource's image
			.def("getResourceAsFont", &CtrlrPanelResourceManager::getResourceAsFont)
	];
}

const String CtrlrPanelResourceManager::getTypeDescription(const CtrlrPanelResourceType type)
{
	switch (type)
	{
		case ImageRes:
			return ("Image");
		case AudioRes:
			return ("Audio");
		case FontRes:
			return ("Font");
		case TextRes:
			return ("Text");
		case XmlRes:
			return ("Xml");
		case DataRes:
		default:
			return ("Data");
	}
}

CtrlrPanelResourceType CtrlrPanelResourceManager::guessType(const File &resourceFile)
{
	// Perf (backported from 8.7.8): identify images from their header instead of decoding them.
	// ImageCache::getFromFile() fully decoded every PNG merely to answer "is this an image?" --
	// 228 decodes per panel load -- even though the resource decodes lazily on first paint.
	{
		unsigned char hdr[8] = {};

		FileInputStream in(resourceFile);
		if (in.openedOk())
			in.read(hdr, 8);

		const bool isPng = (hdr[0] == 0x89 && hdr[1] == 'P' && hdr[2] == 'N' && hdr[3] == 'G');
		const bool isJpg = (hdr[0] == 0xFF && hdr[1] == 0xD8);
		const bool isGif = (hdr[0] == 'G' && hdr[1] == 'I' && hdr[2] == 'F');
		const bool isBmp = (hdr[0] == 'B' && hdr[1] == 'M');

		if (isPng || isJpg || isGif || isBmp || resourceFile.hasFileExtension("ico;tga;webp;tif;tiff"))
		{
			return (ImageRes);
		}
	}

	// Audio ?
	std::unique_ptr<AudioFormatReader> audio(owner.getCtrlrManagerOwner().getAudioFormatManager().createReaderFor(resourceFile));

	if (audio != nullptr)
	{
		return (AudioRes);
	}

	// Font ?
	if (resourceFile.hasFileExtension("ttf") || resourceFile.hasFileExtension("otf"))
	{
		return (FontRes);
	}

	// XML ?
	std::unique_ptr<XmlElement> xml(XmlDocument::parse(resourceFile));

	if (xml != nullptr)
	{
		return (XmlRes);
	}

	// Text ?

	if (resourceFile.hasFileExtension ("txt"))
	{
		return (TextRes);
	}

	return (DataRes);
}

int CtrlrPanelResourceManager::getResourceHashCode(const int resourceIndex)
{
	if (resources[resourceIndex])
	{
		return (resources[resourceIndex]->getHashCode());
	}

	return (-1);
}

int CtrlrPanelResourceManager::getResourceIndexByHashCode(const int hashCode)
{
	for (int i=0; i<resources.size(); i++)
	{
		if (resources[i])
		{
			if (resources[i]->getHashCode() == hashCode)
				return (i);
		}
	}

	return (-1);
}

Result CtrlrPanelResourceManager::restoreState (const ValueTree &savedState)
{
	for (int i=0; i<savedState.getNumChildren(); i++)
	{
		// Updated v8.0.100. The embedded licence is no longer asked here, in the middle of the load:
		// CtrlrManager asks it with confirmEmbeddedLicense() before it makes the panel.

		if (savedState.getChild(i).hasType(Ids::resourceBlob) || savedState.getChild(i).hasType(Ids::resourceImage) || savedState.getChild(i).hasType(Ids::resource))
		{
			Result importResult = importResource (savedState.getChild(i));
			if (!importResult.wasOk())
			{
				if (owner.getDialogStatus())
					WARN(importResult.getErrorMessage());
				else
					_WRN(importResult.getErrorMessage());
			}
		}
	}

	return (Result::ok());
}

namespace
{
	// The licence of an exported panel, as the load showed it before. The text box lives as long
	// as the window.
	struct LicenseAgreementWindow : public AlertWindow
	{
		explicit LicenseAgreementWindow (const ValueTree &licence)
			: AlertWindow ("License agreement", "You must agree to the below license", AlertWindow::QuestionIcon)
		{
			licenseText.setMultiLine(true);
			licenseText.setReadOnly(true);
			// Its own colours, after John Goodland's v8.73: with JUCE 8 the look and feel can give a
			// read-only text box white text on a white background.
			licenseText.setColour(TextEditor::backgroundColourId, Colours::lightsteelblue);
			licenseText.setColour(TextEditor::textColourId, Colours::black);
			licenseText.setText (licence.getProperty(Ids::resourceData));
			licenseText.moveCaretToTop(false);
			licenseText.setSize (500,400);
			addCustomComponent (&licenseText);
			addButton ("Yes", 1);
			addButton ("No", 0);
		}

		TextEditor licenseText;
	};
}

// Added v8.0.100, after John Goodland's confirmEmbeddedLicenseAsync() (his v8.73). Asks for the
// licence before the panel is made, and calls onDone (true) when there is no licence or the user
// agreed to it.
void CtrlrPanelResourceManager::confirmEmbeddedLicenseAsync (const ValueTree &resourcesTree, std::function<void (bool)> onDone)
{
	const ValueTree licence = resourcesTree.getChildWithName (Ids::resourceLicense);

	if (!licence.isValid())
	{
		if (onDone)
			onDone (true);
		return;
	}

	AW::runModalAsync<LicenseAgreementWindow> (std::make_unique<LicenseAgreementWindow> (licence),
		[onDone] (int result, LicenseAgreementWindow &)
		{
			if (onDone)
				onDone (result == 1);
		});
}

// The blocking form, for a plugin's own exported panel: the processor counts the panel's
// parameters in its constructor, so the panel must exist when that returns.
bool CtrlrPanelResourceManager::confirmEmbeddedLicense (const ValueTree &resourcesTree)
{
	const ValueTree licence = resourcesTree.getChildWithName (Ids::resourceLicense);

	if (!licence.isValid())
		return (true);

	LicenseAgreementWindow licenseWindow (licence);

	if (const AW::TestAnswer &hook = AW::testAnswer())
	{
		AW::Request request;
		request.title = licenseWindow.getName();
		request.window = &licenseWindow;
		return (hook (request) != 0);
	}

	return (licenseWindow.runModalLoop() != 0);
}

Array <CtrlrPanelResource*> CtrlrPanelResourceManager::getResourcesCopy()
{
	Array <CtrlrPanelResource*> ret;
	for (int i=0; i<resources.size(); i++)
	{
		ret.add (resources[i]);
	}
	return (ret);
}
