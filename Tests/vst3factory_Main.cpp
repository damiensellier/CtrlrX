// Loads a VST3 module as a host does, and prints for its first processor class
//   CLASS <class id> component      the factory made the component
//   CLASS <class id> null           it did not: a host can't open the plugin
// Not linked with CtrlrX or JUCE code, so nothing of the test binary mixes with the plugin's.

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>

#ifdef __APPLE__
 #include <CoreFoundation/CoreFoundation.h>
#endif

#include "pluginterfaces/base/ipluginbase.h"

int main (int argc, char **argv)
{
    if (argc < 2)
        return 2;
    void *module = dlopen (argv[1], RTLD_NOW | RTLD_LOCAL);
    if (module == nullptr)
    {
        std::printf ("can't load the module: %s\n", dlerror());
        return 1;
    }

#ifdef __APPLE__
    // <bundle>/Contents/MacOS/<binary>
    char bundlePath[4096];
    std::snprintf (bundlePath, sizeof (bundlePath), "%s", argv[1]);
    for (int i = 0; i < 3; ++i)
        if (char *slash = std::strrchr (bundlePath, '/'))
            *slash = 0;
    CFURLRef url = CFURLCreateFromFileSystemRepresentation (nullptr, (const UInt8 *) bundlePath, (CFIndex) std::strlen (bundlePath), true);
    void *entryArgument = CFBundleCreate (nullptr, url);
    const char *entryName = "bundleEntry";
#else
    void *entryArgument = module;
    const char *entryName = "ModuleEntry";
#endif
    auto entry = (bool (*) (void *)) dlsym (module, entryName);
    auto getFactory = (Steinberg::IPluginFactory * (PLUGIN_API *) ()) dlsym (module, "GetPluginFactory");
    if (entry == nullptr || getFactory == nullptr || ! entry (entryArgument))
    {
        std::puts ("the module has no VST3 entry point");
        return 1;
    }

    Steinberg::IPluginFactory *factory = getFactory();
    for (Steinberg::int32 i = 0; factory != nullptr && i < factory->countClasses(); ++i)
    {
        Steinberg::PClassInfo info;
        if (factory->getClassInfo (i, &info) != Steinberg::kResultOk || std::strcmp (info.category, "Audio Module Class") != 0)
            continue;

        // FUnknown
        const Steinberg::TUID unknown = INLINE_UID (0x00000000, 0x00000000, 0xC0000000, 0x00000046);
        void *component = nullptr;
        factory->createInstance (info.cid, unknown, &component);
        std::printf ("CLASS ");
        for (char byte : info.cid)
            std::printf ("%02X", (unsigned) (unsigned char) byte);
        std::printf (" %s\n", component != nullptr ? "component" : "null");
        std::fflush (stdout);
        break;
    }
    std::_Exit (0); // the plugin's threads and static objects are not the subject
}
