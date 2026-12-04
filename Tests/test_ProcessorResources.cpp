#include "test_ProcessorFixture.h"

#include "CtrlrPanel/CtrlrPanel.h"
#include "CtrlrPanel/CtrlrPanelEditor.h"
#include "CtrlrPanel/CtrlrPanelResource.h"
#include "CtrlrPanel/CtrlrPanelResourceManager.h"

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
