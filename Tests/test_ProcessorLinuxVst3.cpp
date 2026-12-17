#include "test_ProcessorFixture.h"
#include "CtrlrPanel/CtrlrPanel.h"
#include "CtrlrLuaManager.h"
#include "Lua/Methods/CtrlrLuaMethodManager.h"

#if JUCE_LINUX

#include <dlfcn.h>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <vector>

#ifdef STR
#undef STR
#endif
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/base/ipluginbase.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstmessage.h"

DEF_CLASS_IID(Steinberg::FUnknown)
DEF_CLASS_IID(Steinberg::IBStream)
DEF_CLASS_IID(Steinberg::Vst::IComponent)
DEF_CLASS_IID(Steinberg::Vst::IEditController)
DEF_CLASS_IID(Steinberg::Vst::IConnectionPoint)

namespace {

// Minimal in-memory Steinberg::IBStream for exercising JuceVST3Component::{getState,setState}
// and JuceVST3EditController::setComponentState without a host run loop.
class MemoryVstStream final : public Steinberg::IBStream
{
public:
    MemoryVstStream() = default;
    MemoryVstStream(const void* src, size_t len)
        : data(static_cast<const uint8_t*>(src), static_cast<const uint8_t*>(src) + len)
    {
    }

    Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID iid, void** obj) override
    {
        if (std::memcmp(iid, Steinberg::FUnknown::iid, sizeof(Steinberg::TUID)) == 0
            || std::memcmp(iid, Steinberg::IBStream::iid, sizeof(Steinberg::TUID)) == 0)
        {
            addRef();
            *obj = static_cast<Steinberg::IBStream*>(this);
            return Steinberg::kResultOk;
        }
        *obj = nullptr;
        return Steinberg::kNoInterface;
    }

    Steinberg::uint32 PLUGIN_API addRef() override { return ++refs; }
    Steinberg::uint32 PLUGIN_API release() override
    {
        const auto r = --refs;
        if (r == 0)
            delete this;
        return r;
    }

    Steinberg::tresult PLUGIN_API read(void* buffer, Steinberg::int32 numBytes, Steinberg::int32* numBytesRead) override
    {
        if (buffer == nullptr || numBytes < 0)
            return Steinberg::kInvalidArgument;
        const size_t avail = pos < data.size() ? data.size() - pos : 0;
        const size_t toRead = std::min(avail, static_cast<size_t>(numBytes));
        if (toRead > 0)
            std::memcpy(buffer, data.data() + pos, toRead);
        pos += toRead;
        if (numBytesRead != nullptr)
            *numBytesRead = static_cast<Steinberg::int32>(toRead);
        return Steinberg::kResultOk;
    }

    Steinberg::tresult PLUGIN_API write(void* buffer, Steinberg::int32 numBytes, Steinberg::int32* numBytesWritten) override
    {
        if (buffer == nullptr || numBytes < 0)
            return Steinberg::kInvalidArgument;
        const size_t end = pos + static_cast<size_t>(numBytes);
        if (end > data.size())
            data.resize(end);
        if (numBytes > 0)
            std::memcpy(data.data() + pos, buffer, static_cast<size_t>(numBytes));
        pos = end;
        if (numBytesWritten != nullptr)
            *numBytesWritten = numBytes;
        return Steinberg::kResultOk;
    }

    Steinberg::tresult PLUGIN_API seek(Steinberg::int64 offset, Steinberg::int32 mode, Steinberg::int64* result) override
    {
        int64_t next = 0;
        switch (mode)
        {
            case kIBSeekSet: next = offset; break;
            case kIBSeekCur: next = static_cast<int64_t>(pos) + offset; break;
            case kIBSeekEnd: next = static_cast<int64_t>(data.size()) + offset; break;
            default: return Steinberg::kInvalidArgument;
        }
        if (next < 0)
            return Steinberg::kInvalidArgument;
        pos = static_cast<size_t>(next);
        if (result != nullptr)
            *result = static_cast<Steinberg::int64>(pos);
        return Steinberg::kResultOk;
    }

    Steinberg::tresult PLUGIN_API tell(Steinberg::int64* result) override
    {
        if (result == nullptr)
            return Steinberg::kInvalidArgument;
        *result = static_cast<Steinberg::int64>(pos);
        return Steinberg::kResultOk;
    }

    const std::vector<uint8_t>& bytes() const { return data; }

private:
    std::atomic<Steinberg::uint32> refs{1};
    std::vector<uint8_t> data;
    size_t pos = 0;
};

struct ScopedEnvVar
{
    std::string name;
    bool hadOld = false;
    std::string oldVal;

    ScopedEnvVar(const char* key, const std::string& val) : name(key)
    {
        if (const char* prev = std::getenv(key))
        {
            hadOld = true;
            oldVal = prev;
        }
        setenv(key, val.c_str(), 1);
    }

    ~ScopedEnvVar()
    {
        if (hadOld)
            setenv(name.c_str(), oldVal.c_str(), 1);
        else
            unsetenv(name.c_str());
    }
};

} // namespace

// Regression test for Linux VST3 hosts and scanners (such as ardour-vst3-scanner) that do not
// attach Steinberg::Linux::IRunLoop before exercising the VST3 factory/component/controller
// lifecycle. Inside CtrlrX.so, JUCE runs its fallback background detail::MessageThread while a
// non-message thread constructs, connects, restores/saves panel+Lua state, and terminates the
// plugin; ScopedPluginMessageThreadLock serializes those entry points with MessageManagerLock.
TEST_F(ProcessorInstance, linux_vst3_lifecycle_without_host_runloop_serializes_with_message_thread)
{
#ifndef CTRLRX_VST3_BINARY
    GTEST_SKIP() << "CtrlrX_VST3 target is not enabled";
#else
    const juce::File vst3So(CTRLRX_VST3_BINARY);
    if (!vst3So.existsAsFile())
    {
#ifdef CI
        FAIL() << "Built VST3 binary missing in CI: " << vst3So.getFullPathName().toStdString();
#else
        GTEST_SKIP() << "Build CtrlrX_VST3 to run this test (" << vst3So.getFullPathName().toStdString() << ")";
#endif
    }

    allowAndRecordDeviceSends();
    ASSERT_NE(loadPanel("fixture_lua_valuechange.panel"), nullptr);
    juce::MemoryBlock panelState;
    processor->getStateInformation(panelState);
    ASSERT_GT(panelState.getSize(), 0u);
    processor.reset();

    juce::TemporaryFile tempHomeDir;
    ASSERT_TRUE(tempHomeDir.getFile().createDirectory());
    const ScopedEnvVar isolatedHome("HOME", tempHomeDir.getFile().getFullPathName().toStdString());

    void* handle = dlopen(vst3So.getFullPathName().toRawUTF8(), RTLD_NOW | RTLD_LOCAL);
    ASSERT_NE(handle, nullptr) << (dlerror() ? dlerror() : "dlopen failed");

    using ModuleEntryFn = bool (*)(void*);
    using ModuleExitFn = bool (*)();
    using GetFactoryFn = Steinberg::IPluginFactory* (*)();

    auto moduleEntry = reinterpret_cast<ModuleEntryFn>(dlsym(handle, "ModuleEntry"));
    auto moduleExit = reinterpret_cast<ModuleExitFn>(dlsym(handle, "ModuleExit"));
    auto getFactory = reinterpret_cast<GetFactoryFn>(dlsym(handle, "GetPluginFactory"));
    ASSERT_NE(moduleEntry, nullptr);
    ASSERT_NE(moduleExit, nullptr);
    ASSERT_NE(getFactory, nullptr);
    ASSERT_TRUE(moduleEntry(handle));

    // Drive the full VST3 scanner lifecycle from a dedicated worker thread (not any JUCE message
    // thread) with no IRunLoop host context, so CtrlrX.so's fallback detail::MessageThread runs
    // concurrently throughout construction, state restore/save, and teardown.
    bool ok = false;
    std::string failure;
    std::thread scannerThread([&]() {
        Steinberg::IPluginFactory* factory = getFactory();
        if (factory == nullptr)
        {
            failure = "GetPluginFactory returned nullptr";
            return;
        }

        Steinberg::TUID componentCid{};
        bool foundAudioClass = false;
        const Steinberg::int32 numClasses = factory->countClasses();
        for (Steinberg::int32 i = 0; i < numClasses; ++i)
        {
            Steinberg::PClassInfo ci{};
            if (factory->getClassInfo(i, &ci) == Steinberg::kResultOk
                && std::strcmp(ci.category, kVstAudioEffectClass) == 0)
            {
                std::memcpy(componentCid, ci.cid, sizeof(Steinberg::TUID));
                foundAudioClass = true;
                break;
            }
        }
        if (!foundAudioClass)
        {
            factory->release();
            failure = "No Audio Module Class found in VST3 factory";
            return;
        }

        for (int iter = 0; iter < 4; ++iter)
        {
            void* compObj = nullptr;
            if (factory->createInstance(componentCid, Steinberg::Vst::IComponent::iid, &compObj) != Steinberg::kResultOk
                || compObj == nullptr)
            {
                failure = "createInstance(IComponent) failed";
                factory->release();
                return;
            }
            auto* component = static_cast<Steinberg::Vst::IComponent*>(compObj);
            if (component->initialize(nullptr) != Steinberg::kResultOk)
            {
                component->release();
                factory->release();
                failure = "IComponent::initialize failed";
                return;
            }

            Steinberg::TUID controllerCid{};
            Steinberg::Vst::IEditController* controller = nullptr;
            void* ctrlObj = nullptr;
            if (component->queryInterface(Steinberg::Vst::IEditController::iid, &ctrlObj) == Steinberg::kResultOk
                && ctrlObj != nullptr)
            {
                controller = static_cast<Steinberg::Vst::IEditController*>(ctrlObj);
            }
            else if (component->getControllerClassId(controllerCid) == Steinberg::kResultOk
                     && factory->createInstance(controllerCid, Steinberg::Vst::IEditController::iid, &ctrlObj)
                            == Steinberg::kResultOk
                     && ctrlObj != nullptr)
            {
                controller = static_cast<Steinberg::Vst::IEditController*>(ctrlObj);
                if (controller->initialize(nullptr) != Steinberg::kResultOk)
                {
                    controller->release();
                    component->terminate();
                    component->release();
                    factory->release();
                    failure = "IEditController::initialize failed";
                    return;
                }
            }

            Steinberg::Vst::IConnectionPoint* compConn = nullptr;
            Steinberg::Vst::IConnectionPoint* ctrlConn = nullptr;
            if (controller != nullptr)
            {
                void* p1 = nullptr;
                void* p2 = nullptr;
                if (component->queryInterface(Steinberg::Vst::IConnectionPoint::iid, &p1) == Steinberg::kResultOk)
                    compConn = static_cast<Steinberg::Vst::IConnectionPoint*>(p1);
                if (controller->queryInterface(Steinberg::Vst::IConnectionPoint::iid, &p2) == Steinberg::kResultOk)
                    ctrlConn = static_cast<Steinberg::Vst::IConnectionPoint*>(p2);
                if (compConn != nullptr && ctrlConn != nullptr)
                {
                    compConn->connect(ctrlConn);
                    ctrlConn->connect(compConn);
                }
            }

            auto* inStream = new MemoryVstStream(panelState.getData(), panelState.getSize());
            const auto setRes = component->setState(inStream);
            if (controller != nullptr)
            {
                inStream->seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
                controller->setComponentState(inStream);
            }
            inStream->release();

            auto* outStream = new MemoryVstStream();
            const auto getRes = component->getState(outStream);
            const size_t savedBytes = outStream->bytes().size();
            outStream->release();

            if (compConn != nullptr && ctrlConn != nullptr)
            {
                compConn->disconnect(ctrlConn);
                ctrlConn->disconnect(compConn);
            }
            if (compConn != nullptr)
                compConn->release();
            if (ctrlConn != nullptr)
                ctrlConn->release();

            if (controller != nullptr)
            {
                // Only call terminate if controller is distinct from component
                if (static_cast<void*>(controller) != static_cast<void*>(component))
                    controller->terminate();
                controller->release();
            }
            component->terminate();
            component->release();

            if (setRes != Steinberg::kResultOk || getRes != Steinberg::kResultOk || savedBytes == 0)
            {
                factory->release();
                failure = "VST3 state round-trip failed";
                return;
            }
        }

        factory->release();
        ok = true;
    });
    scannerThread.join();

    EXPECT_TRUE(moduleExit());
    dlclose(handle);
    tempHomeDir.getFile().deleteRecursively();

    EXPECT_TRUE(ok) << failure;
#endif
}

// Regression test for modal loops (such as LicenseAgreementWindow::runModalLoop() for an exported
// licensed panel or Lua AlertWindow:runModalLoop() in a load callback) invoked while no host
// IRunLoop is attached. Holding a MessageManagerLock from the non-message host thread would
// deadlock inside Component::runModalLoop() -> MessageManager::callSync(); dispatching onto
// detail::MessageThread via callOnPluginMessageThread() runs on the message thread itself so the
// modal dispatch loop services timers/events and returns cleanly.
TEST_F(ProcessorInstance, linux_vst3_modal_loop_during_state_restore_does_not_deadlock)
{
#ifndef CTRLRX_VST3_BINARY
    GTEST_SKIP() << "CtrlrX_VST3 target is not enabled";
#else
    const juce::File vst3So(CTRLRX_VST3_BINARY);
    if (!vst3So.existsAsFile())
    {
#ifdef CI
        FAIL() << "Built VST3 binary missing in CI: " << vst3So.getFullPathName().toStdString();
#else
        GTEST_SKIP() << "Build CtrlrX_VST3 to run this test (" << vst3So.getFullPathName().toStdString() << ")";
#endif
    }

    allowAndRecordDeviceSends();
    CtrlrPanel* panel = loadPanel("fixture_lua_valuechange.panel");
    ASSERT_NE(panel, nullptr);

    const juce::String modalCode =
        "onLoadedModal = function()\n"
        "    _modalWin = AlertWindow(\"ModalTest\", \"Testing modal loop\", AlertWindow.InfoIcon)\n"
        "    _modalWin:addButton(\"OK\", 1, KeyPress(), KeyPress())\n"
        "    timer:setCallback(7, function()\n"
        "        timer:stopTimer(7)\n"
        "        _modalWin:exitModalState(42)\n"
        "    end)\n"
        "    timer:startTimer(7, 25)\n"
        "    local res = _modalWin:runModalLoop()\n"
        "    if res == 42 then\n"
        "        panel:getModulator(\"change-count\"):setValue(42, false)\n"
        "    end\n"
        "end\n";
    panel->getCtrlrLuaManager().getMethodManager().addMethod(
        juce::ValueTree(), "onLoadedModal", modalCode, "luaPanelLoaded");
    panel->setProperty(Ids::luaPanelLoaded, "onLoadedModal", false);

    juce::MemoryBlock panelState;
    processor->getStateInformation(panelState);
    ASSERT_GT(panelState.getSize(), 0u);
    processor.reset();

    juce::TemporaryFile tempHomeDir;
    ASSERT_TRUE(tempHomeDir.getFile().createDirectory());
    const ScopedEnvVar isolatedHome("HOME", tempHomeDir.getFile().getFullPathName().toStdString());

    void* handle = dlopen(vst3So.getFullPathName().toRawUTF8(), RTLD_NOW | RTLD_LOCAL);
    ASSERT_NE(handle, nullptr) << (dlerror() ? dlerror() : "dlopen failed");

    using ModuleEntryFn = bool (*)(void*);
    using ModuleExitFn = bool (*)();
    using GetFactoryFn = Steinberg::IPluginFactory* (*)();

    auto moduleEntry = reinterpret_cast<ModuleEntryFn>(dlsym(handle, "ModuleEntry"));
    auto moduleExit = reinterpret_cast<ModuleExitFn>(dlsym(handle, "ModuleExit"));
    auto getFactory = reinterpret_cast<GetFactoryFn>(dlsym(handle, "GetPluginFactory"));
    ASSERT_NE(moduleEntry, nullptr);
    ASSERT_NE(moduleExit, nullptr);
    ASSERT_NE(getFactory, nullptr);
    ASSERT_TRUE(moduleEntry(handle));

    bool ok = false;
    std::string failure;
    std::vector<uint8_t> roundTripBytes;
    std::thread scannerThread([&]() {
        Steinberg::IPluginFactory* factory = getFactory();
        if (factory == nullptr)
        {
            failure = "GetPluginFactory returned nullptr";
            return;
        }

        Steinberg::TUID componentCid{};
        bool foundAudioClass = false;
        for (Steinberg::int32 i = 0; i < factory->countClasses(); ++i)
        {
            Steinberg::PClassInfo ci{};
            if (factory->getClassInfo(i, &ci) == Steinberg::kResultOk
                && std::strcmp(ci.category, kVstAudioEffectClass) == 0)
            {
                std::memcpy(componentCid, ci.cid, sizeof(Steinberg::TUID));
                foundAudioClass = true;
                break;
            }
        }
        if (!foundAudioClass)
        {
            factory->release();
            failure = "No Audio Module Class found in VST3 factory";
            return;
        }

        void* compObj = nullptr;
        if (factory->createInstance(componentCid, Steinberg::Vst::IComponent::iid, &compObj) != Steinberg::kResultOk
            || compObj == nullptr)
        {
            factory->release();
            failure = "createInstance(IComponent) failed";
            return;
        }
        auto* component = static_cast<Steinberg::Vst::IComponent*>(compObj);
        if (component->initialize(nullptr) != Steinberg::kResultOk)
        {
            component->release();
            factory->release();
            failure = "IComponent::initialize failed";
            return;
        }

        auto* inStream = new MemoryVstStream(panelState.getData(), panelState.getSize());
        const auto setRes = component->setState(inStream);
        inStream->release();

        auto* outStream = new MemoryVstStream();
        const auto getRes = component->getState(outStream);
        roundTripBytes = outStream->bytes();
        outStream->release();

        component->terminate();
        component->release();
        factory->release();

        if (setRes != Steinberg::kResultOk || getRes != Steinberg::kResultOk || roundTripBytes.empty())
        {
            failure = "setState/getState failed during modal load callback";
            return;
        }
        ok = true;
    });
    scannerThread.join();

    EXPECT_TRUE(moduleExit());
    dlclose(handle);
    tempHomeDir.getFile().deleteRecursively();

    ASSERT_TRUE(ok) << failure;
    std::unique_ptr<juce::XmlElement> savedXml(
        CtrlrProcessor::getXmlFromBinary(roundTripBytes.data(), static_cast<int>(roundTripBytes.size())));
    ASSERT_NE(savedXml, nullptr);
    const juce::String xmlText = savedXml->toString();
    EXPECT_TRUE(xmlText.contains("name=\"change-count\"") && xmlText.contains("modulatorValue=\"42"))
        << "Modal AlertWindow loop should have completed with result 42:\n"
        << xmlText.substring(0, 600).toStdString();
#endif
}

#endif // JUCE_LINUX
