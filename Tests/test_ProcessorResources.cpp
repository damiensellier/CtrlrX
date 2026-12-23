#include "test_ProcessorLuaFixture.h" // test_ProcessorFixture.h and the Lua headers

#include "CtrlrComponents/CtrlrComponent.h"
#include "CtrlrModulator/CtrlrModulator.h"
#include "CtrlrPanel/CtrlrPanel.h"
#include "CtrlrPanel/CtrlrPanelEditor.h"
#include "CtrlrPanel/CtrlrPanelResource.h"
#include "CtrlrPanel/CtrlrPanelResourceManager.h"
#include "CtrlrPanel/CtrlrPanelCanvas.h"
#include "Native/CtrlrNative.h"

/**
 * Resources embedded in a panel (.bpanelz, exported instance) are written to the panel's folder in
 * the CtrlrX data directory when the panel loads. A later load of the same panel (same panelUID)
 * finds the files there. The file on disk must follow the embedded data, also when only its
 * content changed and not its size, and the loaded resource must show the new data.
 */
class PanelResources : public ProcessorInstance
{
protected:
    juce::String uid;

    void SetUp() override
    {
        ProcessorInstance::SetUp();
        allowAndRecordDeviceSends(); // the fixture panel opens the mock devices; MIDI is not the subject
        uid = "test-" + juce::Uuid().toString();
    }

    void TearDown() override
    {
        while (processor != nullptr && processor->getManager().getNumPanels() > 0)
        {
            CtrlrPanelEditor *editor = processor->getManager().getPanel (0)->getEditor (false);
            if (editor == nullptr)
                break;
            processor->getManager().removePanel (editor);
        }
        if (processor != nullptr)
            panelFolder().deleteRecursively();
        ProcessorInstance::TearDown();
    }

    juce::File panelFolder() const
    {
        return processor->getManager().getCtrlrPropertiesDirectory().getChildFile (uid);
    }

    // One embedded resource, as an export writes it (CtrlrPanelResource::createTree()).
    static juce::ValueTree embedded (const juce::String &name, const juce::String &fileName, const juce::MemoryBlock &data)
    {
        juce::ValueTree resource (Ids::resource);
        resource.setProperty (Ids::resourceName, name, nullptr);
        resource.setProperty (Ids::resourceFile, fileName, nullptr);
        resource.setProperty (Ids::resourceSize, (juce::int64) data.getSize(), nullptr);
        resource.setProperty (Ids::resourceData, data.toBase64Encoding(), nullptr);
        return resource;
    }

    // The fixture panel under this test's UID, with the given resources embedded. Each call makes
    // a new panel; the ones before stay loaded (as a second plugin instance of the same panel).
    CtrlrPanel *loadWith (const juce::ValueTree &resource)
    {
        juce::ValueTree tree = CtrlrPanel::openXmlPanel (juce::File::getCurrentWorkingDirectory().getChildFile ("fixtures/fixture_lua_values.panel"));
        if (! tree.isValid())
            return nullptr;
        tree.setProperty (Ids::panelUID, uid, nullptr);
        juce::ValueTree list (Ids::resourceExportList);
        list.addChild (resource.createCopy(), -1, nullptr);
        tree.addChild (list, -1, nullptr);
        return processor->getManager().addPanel (tree, true);
    }

    // The fixture panel under this test's UID without embedded resources: the panel of an
    // exported instance, which takes its resources from CtrlrManager::getInstanceResourcesTree().
    CtrlrPanel *loadInstancePanel()
    {
        juce::ValueTree tree = CtrlrPanel::openXmlPanel (juce::File::getCurrentWorkingDirectory().getChildFile ("fixtures/fixture_lua_values.panel"));
        if (! tree.isValid())
            return nullptr;
        tree.setProperty (Ids::panelUID, uid, nullptr);
        return processor->getManager().addPanel (tree, true);
    }

    static juce::MemoryBlock bytes (const char *text)
    {
        return juce::MemoryBlock (text, strlen (text));
    }

    // A 4x4 PNG of one colour, padded with zeros to `size` bytes (a PNG reader stops at the
    // image's end chunk), so two colours can have the same file size.
    static juce::MemoryBlock png (juce::Colour colour, size_t size = 128)
    {
        juce::Image image (juce::Image::RGB, 4, 4, false);
        image.clear (image.getBounds(), colour);
        juce::MemoryOutputStream out;
        juce::PNGImageFormat().writeImageToStream (image, out);
        juce::MemoryBlock data = out.getMemoryBlock();
        if (data.getSize() < size)
            data.setSize (size, true);
        return data;
    }
};

// Same size, other content: the second load writes the new content (the size-only check kept the
// old file) and the loaded resource has it.
TEST_F(PanelResources, same_size_change_is_written_on_the_next_load)
{
    ASSERT_NE(loadWith (embedded ("settings", "settings.bin", bytes ("aaaa"))), nullptr);
    const juce::File onDisk = panelFolder().getChildFile ("settings.bin");
    ASSERT_EQ(onDisk.loadFileAsString(), "aaaa");

    CtrlrPanel *second = loadWith (embedded ("settings", "settings.bin", bytes ("bbbb")));
    ASSERT_NE(second, nullptr);
    EXPECT_EQ(onDisk.loadFileAsString(), "bbbb");

    CtrlrPanelResource *resource = second->getResourceManager().getResource ("settings");
    ASSERT_NE(resource, nullptr);
    EXPECT_EQ(resource->asData().toString(), "bbbb");
}

// Other size: the file was already rewritten, but the loaded resource kept the bytes it read
// before the rewrite.
TEST_F(PanelResources, size_change_reaches_the_loaded_resource)
{
    ASSERT_NE(loadWith (embedded ("settings", "settings.bin", bytes ("aaaa"))), nullptr);

    CtrlrPanel *second = loadWith (embedded ("settings", "settings.bin", bytes ("bbbbbb")));
    ASSERT_NE(second, nullptr);
    EXPECT_EQ(panelFolder().getChildFile ("settings.bin").loadFileAsString(), "bbbbbb");

    CtrlrPanelResource *resource = second->getResourceManager().getResource ("settings");
    ASSERT_NE(resource, nullptr);
    EXPECT_EQ(resource->asData().toString(), "bbbbbb");
    EXPECT_EQ(resource->getSize(), 6);
}

// Images are cached by the resource's hash: after the change the new image shows, not the one a
// panel drew before.
TEST_F(PanelResources, changed_image_shows_on_the_next_load)
{
    const juce::MemoryBlock red = png (juce::Colours::red);
    const juce::MemoryBlock blue = png (juce::Colours::blue);
    ASSERT_EQ(red.getSize(), blue.getSize()) << "the test needs two images of the same size";

    CtrlrPanel *first = loadWith (embedded ("background", "background.png", red));
    ASSERT_NE(first, nullptr);
    ASSERT_EQ(first->getResourceManager().getResourceAsImage ("background").getPixelAt (0, 0), juce::Colours::red);

    CtrlrPanel *second = loadWith (embedded ("background", "background.png", blue));
    ASSERT_NE(second, nullptr);
    EXPECT_EQ(second->getResourceManager().getResourceAsImage ("background").getPixelAt (0, 0), juce::Colours::blue);
}

// The resourceHash stored with the embedded data can be old (a resource reloaded from its source
// file stores a hash of its path and time): the data decides, not the stored value.
TEST_F(PanelResources, stale_stored_hash_does_not_keep_the_old_file)
{
    ASSERT_NE(loadWith (embedded ("settings", "settings.bin", bytes ("aaaa"))), nullptr);
    CtrlrPanelResource *old = processor->getManager().getPanel (0)->getResourceManager().getResource ("settings");
    ASSERT_NE(old, nullptr);

    juce::ValueTree changed = embedded ("settings", "settings.bin", bytes ("bbbbbb"));
    changed.setProperty (Ids::resourceHash, old->getHashCode(), nullptr);
    CtrlrPanel *second = loadWith (changed);
    ASSERT_NE(second, nullptr);
    EXPECT_EQ(panelFolder().getChildFile ("settings.bin").loadFileAsString(), "bbbbbb");
}

// Same content: nothing is written (the load-time gain of the size check stays).
TEST_F(PanelResources, unchanged_resource_is_not_rewritten)
{
    ASSERT_NE(loadWith (embedded ("settings", "settings.bin", bytes ("aaaa"))), nullptr);
    const juce::File onDisk = panelFolder().getChildFile ("settings.bin");
    const juce::Time past (2001, 0, 1, 12, 0);
    ASSERT_TRUE(onDisk.setLastModificationTime (past));

    CtrlrPanel *second = loadWith (embedded ("settings", "settings.bin", bytes ("aaaa")));
    ASSERT_NE(second, nullptr);
    EXPECT_EQ(onDisk.getLastModificationTime(), past);
    EXPECT_EQ(onDisk.loadFileAsString(), "aaaa");
}

// The check compares the embedded text with the resource's content hash: both come from the same
// base64 form, so equal bytes give equal values.
TEST_F(PanelResources, resource_hash_is_the_hash_of_the_embedded_text)
{
    const juce::MemoryBlock data = bytes ("some resource bytes");
    CtrlrPanel *panel = loadWith (embedded ("settings", "settings.bin", data));
    ASSERT_NE(panel, nullptr);
    CtrlrPanelResource *resource = panel->getResourceManager().getResource ("settings");
    ASSERT_NE(resource, nullptr);
    EXPECT_EQ(resource->getHashCode(), (juce::int64) (int) data.toBase64Encoding().hashCode64());
}

// ----------------------------------------------------------------------------------------------
// SVG resources as images
// ----------------------------------------------------------------------------------------------

// 40 x 20, the left half red, the right half blue. (JUCE takes a drawing's own size from its
// viewBox.)
static const char *const twoColourSvg =
    "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"40\" height=\"20\" viewBox=\"0 0 40 20\">"
    "<rect x=\"0\" y=\"0\" width=\"20\" height=\"20\" fill=\"#ff0000\"/>"
    "<rect x=\"20\" y=\"0\" width=\"20\" height=\"20\" fill=\"#0000ff\"/></svg>";

// asImage() can't decode SVG: the image properties drew nothing for an .svg resource.
TEST_F(PanelResources, svg_resource_as_image_has_its_own_size)
{
    CtrlrPanel *panel = loadWith (embedded ("logo", "logo.svg", bytes (twoColourSvg)));
    ASSERT_NE(panel, nullptr);
    const juce::Image image = panel->getResourceManager().getResourceAsImage ("logo");
    ASSERT_TRUE(image.isValid());
    EXPECT_EQ(image.getWidth(), 40);
    EXPECT_EQ(image.getHeight(), 20);
    EXPECT_EQ(image.getPixelAt (5, 10), juce::Colours::red);
    EXPECT_EQ(image.getPixelAt (35, 10), juce::Colours::blue);
}

TEST_F(PanelResources, svg_resource_as_image_at_a_given_size)
{
    CtrlrPanel *panel = loadWith (embedded ("logo", "logo.svg", bytes (twoColourSvg)));
    ASSERT_NE(panel, nullptr);
    const juce::Image image = panel->getResourceManager().getResourceAsImage ("logo", 200, 50);
    ASSERT_TRUE(image.isValid());
    EXPECT_EQ(image.getWidth(), 200);
    EXPECT_EQ(image.getHeight(), 50);
    EXPECT_EQ(image.getPixelAt (10, 25), juce::Colours::red);
    EXPECT_EQ(image.getPixelAt (190, 25), juce::Colours::blue);
}

TEST_F(PanelResources, bitmap_resource_keeps_its_size)
{
    CtrlrPanel *panel = loadWith (embedded ("background", "background.png", png (juce::Colours::red)));
    ASSERT_NE(panel, nullptr);
    const juce::Image image = panel->getResourceManager().getResourceAsImage ("background", 100, 100);
    EXPECT_EQ(image.getWidth(), 4);
    EXPECT_EQ(image.getPixelAt (0, 0), juce::Colours::red);
    EXPECT_EQ(panel->getResourceManager().getResourceAsDrawable ("background"), nullptr);
}

// Both forms from panel Lua: the 3-argument form must not make the 1-argument form ambiguous.
TEST_F(PanelResources, lua_get_resource_as_image_has_both_forms)
{
    CtrlrPanel *panel = loadWith (embedded ("logo", "logo.svg", bytes (twoColourSvg)));
    ASSERT_NE(panel, nullptr);
    CtrlrLuaManager &lua = panel->getCtrlrLuaManager();
    ASSERT_TRUE(lua.runCode ("_natural = resources:getResourceAsImage(\"logo\"):getWidth()\n"
                             "_sized = resources:getResourceAsImage(\"logo\", 64, 16):getWidth()", "test"))
        << lua.getLastError();

    lua_State *L = lua.getLuaState();
    lua_getglobal (L, "_natural");
    lua_getglobal (L, "_sized");
    EXPECT_EQ(lua_tonumber (L, -2), 40);
    EXPECT_EQ(lua_tonumber (L, -1), 64);
    lua_pop (L, 2);
}

// A stretched SVG panel background is drawn at the canvas size, also after the canvas grew: the
// colour edge in the middle stays sharp. An image of the drawing's own size (40 x 20), stretched
// 20 times, would blend the two colours over about 20 pixels.
TEST_F(PanelResources, svg_background_stays_sharp_when_the_canvas_grows)
{
    CtrlrPanel *panel = loadWith (embedded ("logo", "logo.svg", bytes (twoColourSvg)));
    ASSERT_NE(panel, nullptr);
    CtrlrPanelEditor *editor = panel->getEditor (false);
    ASSERT_NE(editor, nullptr);
    CtrlrPanelCanvas *canvas = editor->getCanvas();
    ASSERT_NE(canvas, nullptr);

    canvas->setSize (40, 20);
    editor->setProperty (Ids::uiPanelImageLayout, juce::RectanglePlacement::stretchToFit);
    editor->setProperty (Ids::uiPanelImageResource, "logo");
    canvas->setSize (800, 400);

    const juce::Image shot = canvas->createComponentSnapshot (canvas->getLocalBounds(), false, 1.0f);
    EXPECT_EQ(shot.getPixelAt (397, 200), juce::Colours::red);
    EXPECT_EQ(shot.getPixelAt (403, 200), juce::Colours::blue);
    EXPECT_EQ(shot.getPixelAt (5, 5), juce::Colours::red);
    EXPECT_EQ(shot.getPixelAt (795, 395), juce::Colours::blue);
}

/**
 * A uiGroup of a saved panel: its label settings and its background image show right after the
 * load, without a resize or a property change. The label settings must get through while the
 * component restores its state, and the image resource must be found then (resources are loaded
 * lazily since #341). John Goodland's line lost both and fixed them in v8.31 and v8.32.
 */
class GroupRestore : public PanelResources
{
protected:
    CtrlrPanel *loadGroup()
    {
        juce::ValueTree tree = CtrlrPanel::openXmlPanel (juce::File::getCurrentWorkingDirectory().getChildFile ("fixtures/fixture_lua_values.panel"));
        if (! tree.isValid())
            return nullptr;
        tree.setProperty (Ids::panelUID, uid, nullptr);

        juce::ValueTree list (Ids::resourceExportList);
        list.addChild (embedded ("background", "background.png", png (juce::Colours::red)), -1, nullptr);
        tree.addChild (list, -1, nullptr);

        juce::ValueTree component (Ids::component);
        for (const auto &[id, value] : std::initializer_list<std::pair<juce::Identifier, juce::var>> {
                 { Ids::uiType, "uiGroup" },
                 { Ids::componentLayerUid, "2a4cf744000000008504000000000000" },
                 { Ids::componentRectangle, "10 10 200 120" },
                 { Ids::uiGroupText, "Old label" },
                 { Ids::uiGroupTextColour, "ffaa0000" },
                 { Ids::uiGroupTextPlacement, "right" },
                 { Ids::uiGroupTextFont, "<Sans-Serif>;22;0;0;0;0;1;3" },
                 { Ids::uiGroupTextMargin, 9 },
                 { Ids::componentLabelVisible, true },
                 { Ids::uiGroupBackgroundGradientType, 0 },
                 { Ids::uiGroupBackgroundColour1, "ff00aa00" },
                 { Ids::uiGroupBackgroundColour2, "ff00aa00" },
                 { Ids::uiGroupBackgroundImage, "background" },
                 { Ids::uiGroupBackgroundImageLayout, 8192 },
                 { Ids::uiGroupBackgroundImageAlpha, 255 } })
            component.setProperty (id, value, nullptr);

        juce::ValueTree modulator (Ids::modulator);
        modulator.setProperty (Ids::name, "group", nullptr);
        modulator.addChild (component, -1, nullptr);
        tree.addChild (modulator, -1, nullptr);

        return processor->getManager().addPanel (tree, true);
    }

    juce::Label *groupLabel (juce::Component &group, const juce::String &text)
    {
        for (auto *child : group.getChildren())
            if (auto *label = dynamic_cast<juce::Label *> (child))
                if (label->getText() == text)
                    return label;
        return nullptr;
    }
};

TEST_F(GroupRestore, saved_label_settings_show_after_load)
{
    CtrlrPanel *panel = loadGroup();
    ASSERT_NE(panel, nullptr);
    CtrlrComponent *group = panel->getModulator ("group")->getComponent();
    ASSERT_NE(group, nullptr);

    juce::Label *label = groupLabel (*group, "Old label");
    ASSERT_NE(label, nullptr) << "the group's label doesn't show the saved text";
    EXPECT_EQ(label->findColour (juce::Label::textColourId), juce::Colour (0xffaa0000));
    EXPECT_EQ(label->getJustificationType(), juce::Justification (juce::Justification::right));
    EXPECT_NEAR(label->getFont().getHeight(), 22.0f, 0.5f);
    EXPECT_EQ(label->getX(), 9);
    EXPECT_TRUE(label->isVisible());
}

TEST_F(GroupRestore, background_image_shows_after_load)
{
    CtrlrPanel *panel = loadGroup();
    ASSERT_NE(panel, nullptr);
    CtrlrComponent *group = panel->getModulator ("group")->getComponent();
    ASSERT_NE(group, nullptr);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);

    const juce::Image shot = group->createComponentSnapshot (group->getLocalBounds(), false, 1.0f);
    EXPECT_EQ(shot.getPixelAt (100, 90), juce::Colours::red) << "the background image is not drawn (green: only the fill)";
}

/**
 * An exported instance carries its resources in its binary. The first start imports them and,
 * once the panel has loaded, writes the marker .delete_me_to_reload_resources next to the
 * settings; later starts skip the import. The marker holds a fingerprint of the embedded
 * resources, so the first start of a new build of the panel imports them again. Each test keeps
 * its settings (and so the marker and the panel folders) in a temporary folder of its own.
 */
class InstanceResources : public PanelResources
{
protected:
    // The binary's embedded resources, as CtrlrNative::getDefaultResources() reads them.
    struct EmbeddedResources : public CtrlrNative
    {
        juce::MemoryBlock data;
        const juce::Result getDefaultResources (juce::MemoryBlock &out) override
        {
            out = data;
            return juce::Result::ok();
        }
    } binary;

    juce::File settingsFolder;

    void SetUp() override
    {
        PanelResources::SetUp();
        settingsFolder = juce::File::getSpecialLocation (juce::File::tempDirectory)
                             .getChildFile ("ctrlrx_instance_" + juce::Uuid().toString());
        ASSERT_TRUE(settingsFolder.createDirectory().wasOk());
        juce::PropertiesFile::Options options;
        options.applicationName = "CtrlrX";
        options.filenameSuffix = ".settings";
        options.folderName = settingsFolder.getFullPathName();
        options.osxLibrarySubFolder = "Application Support";
        processor->getManager().getCtrlrProperties().getProperties().setStorageParameters (options);
        ASSERT_EQ(marker().getParentDirectory(), settingsFolder);
    }

    void TearDown() override
    {
        PanelResources::TearDown();
        settingsFolder.deleteRecursively();
    }

    juce::File marker() { return processor->getManager().getInstanceResourcesMarkerFile(); }

    // An export's resources section: the resource list, gzipped.
    static juce::MemoryBlock exportedResources (const juce::ValueTree &resource)
    {
        juce::ValueTree list (Ids::resourceExportList);
        list.addChild (resource.createCopy(), -1, nullptr);
        juce::MemoryOutputStream out;
        {
            juce::GZIPCompressorOutputStream gzip (out);
            list.writeToStream (gzip);
        }
        return out.getMemoryBlock();
    }

    // A start of the instance: true when it imports the embedded resources.
    bool startImports()
    {
        CtrlrManager &manager = processor->getManager();
        manager.getInstanceResourcesTree() = juce::ValueTree();
        EXPECT_TRUE(manager.importInstanceResources (&binary).wasOk());
        return manager.getInstanceResourcesTree().isValid();
    }

    void panelLoaded() { processor->getManager().markInstanceResourcesImported(); }
};

TEST_F(InstanceResources, a_build_imports_its_resources_once)
{
    binary.data = exportedResources (embedded ("settings", "settings.bin", bytes ("aaaa")));
    EXPECT_TRUE(startImports());
    EXPECT_FALSE(marker().exists()) << "the marker is written once the panel has loaded";
    EXPECT_TRUE(startImports()) << "the panel never loaded: import again";
    panelLoaded();
    EXPECT_TRUE(marker().existsAsFile());
    EXPECT_FALSE(startImports());
}

// An upgrade: the user installs a new build of the exported panel. 5.6.37's marker was a plain
// file, so the new build's resources were never imported.
TEST_F(InstanceResources, a_new_build_imports_its_resources_again)
{
    binary.data = exportedResources (embedded ("settings", "settings.bin", bytes ("aaaa")));
    ASSERT_TRUE(startImports());
    panelLoaded();

    binary.data = exportedResources (embedded ("settings", "settings.bin", bytes ("bbbb")));
    EXPECT_TRUE(startImports());
    panelLoaded();
    EXPECT_FALSE(startImports());
}

// The marker of an older build is an empty file: the first start of this build imports once.
TEST_F(InstanceResources, an_older_builds_marker_imports_once)
{
    ASSERT_TRUE(marker().create().wasOk());
    binary.data = exportedResources (embedded ("settings", "settings.bin", bytes ("aaaa")));
    EXPECT_TRUE(startImports());
    panelLoaded();
    EXPECT_FALSE(startImports());
}

TEST_F(InstanceResources, a_deleted_marker_imports_again)
{
    binary.data = exportedResources (embedded ("settings", "settings.bin", bytes ("aaaa")));
    ASSERT_TRUE(startImports());
    panelLoaded();
    ASSERT_TRUE(marker().deleteFile());
    EXPECT_TRUE(startImports());
}

// The whole path: an upgrade with a changed image of the same size shows the new image.
TEST_F(InstanceResources, an_upgrade_shows_the_new_image)
{
    binary.data = exportedResources (embedded ("background", "background.png", png (juce::Colours::red)));
    ASSERT_TRUE(startImports());
    CtrlrPanel *first = loadInstancePanel();
    ASSERT_NE(first, nullptr);
    ASSERT_EQ(first->getResourceManager().getResourceAsImage ("background").getPixelAt (0, 0), juce::Colours::red);
    panelLoaded();

    binary.data = exportedResources (embedded ("background", "background.png", png (juce::Colours::blue)));
    startImports();
    CtrlrPanel *second = loadInstancePanel();
    ASSERT_NE(second, nullptr);
    EXPECT_EQ(second->getResourceManager().getResourceAsImage ("background").getPixelAt (0, 0), juce::Colours::blue);
}
