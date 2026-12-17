#include "stdafx.h"
#ifdef __linux__ // Updated v5.6.35. Thanks to @dnaldoog. SEE: https://github.com/damiensellier/CtrlrX/pull/193#issuecomment-3561230356
#define PACKAGE "Ctrlr"

#include "CtrlrMacros.h"
#include "BinaryData.h"
#include "CtrlrLinux.h"
#include "CtrlrInstanceExport.h"
#include "CtrlrPanel/CtrlrPanel.h"
#include "CtrlrPanel/CtrlrPanelResource.h"
#include "CtrlrManager/CtrlrManager.h"
#include "CtrlrInlineUtilitiesGUI.h"
#include <sys/types.h>
#include <sys/stat.h>
#include "keys.h"
#include <fstream>
#include <sstream>
#include <vector>
#include <cstring>  // For strlen, memcpy
#include <dlfcn.h>

// --- Utility Functions ---

static MemoryBlock hexToBytes(const String& hexString) {
    MemoryBlock result;
    String cleaned = hexString.removeCharacters(" \t\r\n");
    
    for (int i = 0; i < cleaned.length(); i += 2) {
        if (i + 1 < cleaned.length()) {
            String byteStr = cleaned.substring(i, i + 2);
            uint8 byte = (uint8)byteStr.getHexValue32();
            result.append(&byte, 1);
        }
    }
    return result;
}

static MemoryBlock stringToFixedBytes(const String& str, int fixedSize) {
    MemoryBlock result;
    result.setSize(fixedSize, true);
    
    const char* chars = str.toUTF8();
    int copySize = jmin(fixedSize, (int)strlen(chars));
    memcpy(result.getData(), chars, copySize);
    
    return result;
}

static MemoryBlock makeUtf16Buffer(const String &text, const String &templateText) {
    int targetCharCount = templateText.length();
    MemoryBlock block(targetCharCount * 2, true);
    
    String paddedText =
        text.length() > targetCharCount ? text.substring(0, targetCharCount) : text.paddedRight(' ', targetCharCount);
    
    const CharPointer_UTF16 utf16Ptr = paddedText.toUTF16();
    block.copyFrom(utf16Ptr.getAddress(), 0, targetCharCount * 2);
    return block;
}

static int replaceAllOccurrences(MemoryBlock& target, const MemoryBlock& search, const MemoryBlock& replace) {
    if (search.getSize() != replace.getSize() || search.getSize() == 0) {
        return 0;
    }
    
    int count = 0;
    const uint8* data = static_cast<const uint8*>(target.getData());
    size_t dataSize = target.getSize();
    size_t searchSize = search.getSize();
    
    for (size_t i = 0; i <= dataSize - searchSize; ++i) {
        if (memcmp(data + i, search.getData(), searchSize) == 0) {
            target.copyFrom(replace.getData(), (int)i, replace.getSize());
            data = static_cast<const uint8*>(target.getData());
            count++;
        }
    }
    
    return count;
}

// The running program. JUCE's currentApplicationFile is the name it was started with: for a relative
// name, a file in whatever directory is current now.
static File getHostExecutable()
{
    const File exe = File("/proc/self/exe").getLinkedTarget();
    return exe.existsAsFile() ? exe : File::getSpecialLocation(File::currentApplicationFile);
}

// FIX: Improved detection logic for VST2 .so files on Linux
static File getVST3PluginPath()
{
    // Added v8.0.100: resolve the module that actually owns this function via dladdr first.
    // Scanning /proc/self/maps returns whichever .vst3 module is mapped at the lowest virtual
    // address in the host process, loading the wrong panel when multiple exported VST3 panels
    // share one host.
    Dl_info moduleInfo;
    if (dladdr (reinterpret_cast<void*> (&getVST3PluginPath), &moduleInfo) != 0 && moduleInfo.dli_fname != nullptr)
    {
        const File self (String::fromUTF8 (moduleInfo.dli_fname));

        if (self.getFullPathName().contains (".vst3/Contents/"))
            return self;
    }

    std::ifstream maps("/proc/self/maps");
    std::string line;
    
    // Get the path of the host executable (REAPER in this case)
    File hostExe = getHostExecutable();
    
    while (std::getline(maps, line)) {
        if (line.find(".so") != std::string::npos) {
            
            size_t pathStart = line.find('/');
            if (pathStart != std::string::npos) {
                std::string path = line.substr(pathStart);
                size_t soEnd = path.find(".so");
                if (soEnd != std::string::npos) {
                    path = path.substr(0, soEnd + 3);
                    File currentFile = File(String(path));
                    
                    // 1. VST3 detection (high confidence, return immediately)
                    if (path.find(".vst3/Contents/") != std::string::npos) {
                        _DBG("Detection: Found VST3 path: " + currentFile.getFullPathName());
                        return currentFile;
                    }
                    
                    // 2. VST2 detection: It must be a loaded .so file and NOT the host executable.
                    if (currentFile != hostExe) {
                        // Check if the path contains common VST paths or user paths (to exclude system libs like libc.so)
                        if (currentFile.getFullPathName().contains("/.vst/") ||
                            currentFile.getFullPathName().contains("/vst/") ||
                            currentFile.getFullPathName().contains("/plugins/") ||
                            currentFile.getFullPathName().contains("CtrlrX.so"))
                        {
                            _DBG("Detection: Found VST2 path: " + currentFile.getFullPathName());
                            return currentFile;
                        }
                    }
                }
            }
        }
    }
    
    // Fallback: Returns the host executable path if no plugin is found (this is the standalone case).
    return hostExe;
}

static bool isVST2Plugin() {
    File me = getVST3PluginPath();
    bool hasSOExtension = me.hasFileExtension(".so");
    bool notInVST3 = !me.getFullPathName().contains(".vst3/");
    // Also explicitly check if the path is NOT the host executable path
    bool isNotHost = (me != getHostExecutable());
    
    return isNotHost && hasSOExtension && notInVST3;
}

static String sanitizeAppId(const String &name) {
    String clean = name.toLowerCase().retainCharacters("abcdefghijklmnopqrstuvwxyz0123456789-_ ");
    clean = clean.replaceCharacter(' ', '-');
    while (clean.contains("--")) {
        clean = clean.replace("--", "-");
    }
    return clean.trim();
}

// --- SimpleEmbeddedDataManager Class ---
class SimpleEmbeddedDataManager
{
public:
    struct DataSection {
        std::string name;
        size_t offset;
        size_t size;
        bool compressed;
    };
    
    static const std::string MAGIC_HEADER;
    static const std::string SECTION_DELIMITER;
    
private:
    std::vector<DataSection> sections;
    std::string filePath;
    
    bool findSections(std::ifstream& file) {
        sections.clear();
        file.seekg(0, std::ios::end);
        size_t fileSize = file.tellg();
        
        size_t searchSize = std::min((size_t)8192, fileSize);
        size_t searchStart = fileSize - searchSize;
        
        file.seekg(searchStart);
        std::string buffer(searchSize, '\0');
        file.read(&buffer[0], searchSize);
        
        size_t headerPos = buffer.rfind(MAGIC_HEADER);
        
        if (headerPos != std::string::npos) {
            size_t absolutePos = searchStart + headerPos;
            return parseSections(file, absolutePos + MAGIC_HEADER.length());
        }
        
        return false;
    }
    
    bool parseSections(std::ifstream& file, size_t startPos) {
        file.seekg(startPos);
        std::string line;
        
        while (std::getline(file, line)) {
            if (line == SECTION_DELIMITER) break;
            
            std::istringstream iss(line);
            std::string name, offsetStr, sizeStr, compressedStr;
            
            if (std::getline(iss, name, ':') &&
                std::getline(iss, offsetStr, ':') &&
                std::getline(iss, sizeStr, ':') &&
                std::getline(iss, compressedStr)) {
                
                if (name.empty() || offsetStr.empty() || sizeStr.empty() || compressedStr.empty()) {
                    continue;
                }
                
                try {
                    DataSection section;
                    section.name = name;
                    section.offset = std::stoull(offsetStr);
                    section.size = std::stoull(sizeStr);
                    section.compressed = (compressedStr == "1");
                    sections.push_back(section);
                } catch (const std::exception&) {
                    continue;
                }
            }
        }
        
        return !sections.empty();
    }
    
public:
    SimpleEmbeddedDataManager(const std::string& path) : filePath(path) {}
    
    bool initialize() {
        std::ifstream file(filePath, std::ios::binary);
        if (!file.is_open()) return false;
        return findSections(file);
    }
    
    bool readSection(const std::string& sectionName, MemoryBlock& output) {
        std::ifstream file(filePath, std::ios::binary);
        if (!file.is_open()) return false;
        
        for (const auto& section : sections) {
            if (section.name == sectionName) {
                file.seekg(section.offset);
                
                MemoryBlock rawData;
                rawData.setSize(section.size, false);
                file.read(static_cast<char*>(rawData.getData()), section.size);
                
                output = rawData;
                return true;
            }
        }
        return false;
    }
    
    bool writeSection(const std::string& sectionName, const MemoryBlock& data) {
        std::ifstream originalFile(filePath, std::ios::binary);
        if (!originalFile.is_open()) return false;
        
        originalFile.seekg(0, std::ios::end);
        size_t originalSize = originalFile.tellg();
        originalFile.seekg(0, std::ios::beg);
        
        MemoryBlock originalData;
        originalData.setSize(originalSize, false);
        originalFile.read(static_cast<char*>(originalData.getData()), originalSize);
        originalFile.close();
        
        size_t dataOffset = originalSize;
        bool sectionExists = false;
        
        for (auto& section : sections) {
            if (section.name == sectionName) {
                section.offset = dataOffset;
                section.size = data.getSize();
                section.compressed = false;
                sectionExists = true;
                break;
            }
        }
        
        if (!sectionExists) {
            DataSection newSection;
            newSection.name = sectionName;
            newSection.offset = dataOffset;
            newSection.size = data.getSize();
            newSection.compressed = false;
            sections.push_back(newSection);
        }
        
        std::string tempPath = filePath + ".tmp";
        std::ofstream newFile(tempPath, std::ios::binary);
        if (!newFile.is_open()) return false;
        
        newFile.write(static_cast<const char*>(originalData.getData()), originalData.getSize());
        newFile.write(static_cast<const char*>(data.getData()), data.getSize());
        
        newFile << MAGIC_HEADER;
        for (const auto& section : sections) {
            newFile << section.name << ":" << section.offset << ":"
            << section.size << ":" << (section.compressed ? "1" : "0") << "\n";
        }
        newFile << SECTION_DELIMITER << "\n";
        
        newFile.close();
        
        return (rename(tempPath.c_str(), filePath.c_str()) == 0);
    }
};

const std::string SimpleEmbeddedDataManager::MAGIC_HEADER = "\n\n__CTRLR_EMBEDDED_DATA_V2__\n";
const std::string SimpleEmbeddedDataManager::SECTION_DELIMITER = "__END_SECTIONS__";


// --- CtrlrLinux Implementation ---

static File findSoInsideVst3Bundle(const File &bundleDir)
{
    if (!bundleDir.isDirectory())
        return File();

    Array<File> modules;
    bundleDir.getChildFile("Contents").findChildFiles(modules, File::findFiles, true, "*.so");
    return modules.isEmpty() ? File() : modules.getFirst();
}

static File resolveLinuxExportTemplate(const CtrlrExportOptions &options, String &errorOut)
{
    if (options.templateFile != File())
    {
        if (options.templateFile.isDirectory() && options.templateFile.getFileName().endsWithIgnoreCase(".vst3"))
        {
            const File so = findSoInsideVst3Bundle(options.templateFile);
            if (so.existsAsFile())
                return so;
            errorOut = "No .so module found inside VST3 template bundle: " + options.templateFile.getFullPathName();
            return File();
        }
        if (options.templateFile.existsAsFile())
            return options.templateFile;

        errorOut = "Export template does not exist: " + options.templateFile.getFullPathName();
        return File();
    }

    const File detected = getVST3PluginPath();
    if (!options.nonInteractive || !options.outputFile.getFileName().endsWithIgnoreCase(".vst3")
        || detected.getFullPathName().contains(".vst3/Contents/"))
    {
        return detected;
    }

    const File exeDir = getHostExecutable().getParentDirectory();
    const File candidates[] = {
        exeDir.getParentDirectory().getChildFile("VST3/CtrlrX.vst3"),
        exeDir.getParentDirectory().getChildFile("vst3/CtrlrX.vst3"),
        File("/usr/share/ctrlrx/vst3/CtrlrX.vst3"),
        File("/usr/lib/vst3/CtrlrX.vst3")
    };
    for (const auto &candidate : candidates)
    {
        const File so = findSoInsideVst3Bundle(candidate);
        if (so.existsAsFile())
            return so;
    }

    errorOut = "No VST3 template binary found; pass --export-template=<CtrlrX.vst3 or CtrlrX.so>";
    return File();
}

CtrlrLinux::CtrlrLinux(CtrlrManager &_owner) : owner(_owner) {}
CtrlrLinux::~CtrlrLinux() {}

// Shows the chooser with FC::saveFileAsync() and writes the instance in its callback.
void CtrlrLinux::exportWithDefaultPanel(CtrlrPanel *panelToWrite, const bool isRestricted, const bool signPanel,
                                        std::function<void (juce::Result)> callback)
{
    CtrlrExportOptions options;
    options.isRestricted = isRestricted;
    options.signPanel = signPanel;
    options.nonInteractive = false;
    exportWithDefaultPanel(panelToWrite, options, std::move(callback));
}

void CtrlrLinux::exportWithDefaultPanel(CtrlrPanel *panelToWrite, const CtrlrExportOptions &options,
                                        std::function<void (juce::Result)> callback)
{
    if (panelToWrite == nullptr) {
        if (callback)
            callback (Result::fail("Linux native, panel pointer is invalid"));
        return;
    }

    String templateError;
    File me = resolveLinuxExportTemplate(options, templateError);
    if (templateError.isNotEmpty())
    {
        if (callback)
            callback (Result::fail(templateError));
        return;
    }

    // Check if the template binary is a VST3, VST2, or Standalone binary
    File parentDir = me.getParentDirectory();
    File contentsDir = parentDir.getParentDirectory();
    File bundleDir = contentsDir.getParentDirectory();

    bool isVST3 = bundleDir.getFileName().endsWithIgnoreCase(".vst3");
    bool isVST2 = !isVST3 && me.hasFileExtension(".so")
                  && me != getHostExecutable();

    // Cast bool to int to fix the compile error
    _DBG("Export detection: isVST3=" + String((int)isVST3) + ", isVST2=" + String((int)isVST2));
    _DBG("Current binary path: " + me.getFullPathName());

    if (options.nonInteractive)
    {
        if (options.outputFile == File())
        {
            if (callback)
                callback (Result::fail("No export output path specified"));
            return;
        }
        writeInstance(panelToWrite, me, options.outputFile, isVST3, isVST2, options, callback);
        return;
    }

    String panelName = File::createLegalFileName(panelToWrite->getProperty(Ids::name));
    
    // Build suggested file based on type
    File suggestedFile;
    String filePattern;
    
    if (isVST3) {
        suggestedFile = bundleDir.getParentDirectory().getChildFile(panelName + ".vst3");
        filePattern = ".vst3";
    } else if (isVST2) {
        // VST2: Suggest and enforce .so
        suggestedFile = me.getParentDirectory().getChildFile(panelName + ".so");
        filePattern = "*.so";
        _DBG("VST2 export detected. suggestedFile = " + suggestedFile.getFullPathName());
    } else {
        // STANDALONE (isVST3=0, isVST2=0): Suggest and export without extension
        suggestedFile = me.getParentDirectory().getChildFile(panelName);
        filePattern = "*"; // No required pattern
        _DBG("Standalone export detected. suggestedFile = " + suggestedFile.getFullPathName());
    }
    
    WeakReference<CtrlrPanel> panelRef (panelToWrite);
    
    // Added v8.0.100, after John Goodland's version (his v8.53): a Standalone export can go to the
    // user's program folder without a chooser. An existing file there is replaced only after a question.
    const File target = isVST3 || isVST2 ? File() : CtrlrInstanceExport::getInstallTarget(*panelToWrite);
    if (target != File()) {
        const auto install = [this, panelRef, me, options, callback] (const File &file) {
            if (panelRef == nullptr) {
                if (callback)
                    callback (Result::fail("User cancelled the export operation."));
                return;
            }
            writeInstance(panelRef.get(), me, file, false, false, options, callback);
        };
        if (target.existsAsFile())
            AW::showOkCancelBox(AlertWindow::QuestionIcon, "File Already Exists",
                                "\"" + target.getFullPathName() + "\" already exists. Do you want to overwrite it?",
                                "Overwrite", "Cancel", nullptr,
                                [install, target] (bool overwrite) { install(overwrite ? target : File()); });
        else
            install(target);
        return;
    }
    
    FC::saveFileAsync(CTRLR_NEW_INSTANCE_DIALOG_TITLE, suggestedFile, filePattern,
                      panelToWrite->getOwner().getProperty(Ids::ctrlrNativeFileDialogs),
                      [this, panelRef, me, isVST3, isVST2, options, callback] (const File &chosenFile) {
        // The panel may have been closed while the chooser was open.
        if (panelRef == nullptr)
        {
            if (callback)
                callback (Result::fail("User cancelled the export operation."));
            return;
        }
        writeInstance(panelRef.get(), me, chosenFile, isVST3, isVST2, options, callback);
    });
}

// The part of the export after the chooser. chosenFile is empty for Cancel. The callback gets the
// result, after the licence questions of exportPanelAsync().
void CtrlrLinux::writeInstance(CtrlrPanel *panelToWrite, const File &me, File chosenFile,
                               const bool isVST3, const bool isVST2, const CtrlrExportOptions &options,
                               std::function<void (juce::Result)> callback)
{
    const auto fail = [&callback] (const Result &res) {
        if (callback)
            callback (res);
    };
    File newMe;
    
    if (chosenFile != File())
    {
        _DBG("FileChooser returned: " + chosenFile.getFullPathName());
        
        if (isVST3) {
            if (!chosenFile.getFileName().endsWithIgnoreCase(".vst3")) {
                chosenFile = chosenFile.withFileExtension(".vst3");
            }
            
            const String archDirName = me.getFullPathName().contains(".vst3/Contents/")
                                           ? me.getParentDirectory().getFileName()
                                           : String("x86_64-linux");
            File bundleDir = chosenFile;
            File binaryDir = bundleDir.getChildFile("Contents").getChildFile(archDirName);
            String binaryName = bundleDir.getFileNameWithoutExtension() + ".so";
            File binaryFile = binaryDir.getChildFile(binaryName);
            
            if (!binaryDir.createDirectory()) {
                return fail (Result::fail("Failed to create VST3 bundle directory structure"));
            }
            
            if (!me.copyFileTo(binaryFile)) {
                return fail (Result::fail("Linux native, VST3 copyFileTo failed"));
            }
            
            newMe = binaryFile;
        }
        else {
            // --- Logic for VST2 (isVST2=1) and Standalone (isVST2=0) ---
            
            newMe = chosenFile; // Start with the file the user chose
            
            if (isVST2) {
                // If VST2, we MUST ensure it has the .so extension
                if (!newMe.getFullPathName().endsWith(".so")) {
                    newMe = newMe.withFileExtension(".so");
                    _DBG("VST2 export: Added missing .so extension, now = " + newMe.getFullPathName());
                } else {
                    _DBG("VST2 export: Already has .so extension");
                }
            } else {
                // If Standalone, we keep the file name exactly as chosen (no forced extension)
                _DBG("Standalone export: Final file created without extension = " + newMe.getFullPathName());
            }
            
            // An instance keeps its settings in a folder with the panel's name in the home folder,
            // so this is easy to choose there
            if (newMe.isDirectory()) {
                return fail (Result::fail("\"" + newMe.getFullPathName() + "\" is a folder. Choose another name or place."));
            }
            
            // The panel is added to the copy, so never write to the running program itself
            if (newMe == me) {
                return fail (Result::fail("\"" + newMe.getFullPathName() + "\" is the running program. Choose another name or place."));
            }
            
            if (!newMe.getParentDirectory().createDirectory() || !me.copyFileTo(newMe)) {
                return fail (Result::fail("Linux native, can't copy \"" + me.getFullPathName() + "\" to \"" + newMe.getFullPathName() + "\""));
            }
            
            _DBG("VST2/Standalone export: Final file created = " + newMe.getFullPathName());
        }
    }
    else
    {
        return fail (Result::fail("User cancelled the export operation."));
    }
    
    // Export panel data
    CtrlrPanel p(owner, "", 0);
    WeakReference<CtrlrPanel> panelRef (panelToWrite);
    p.exportPanelAsync(panelToWrite, File(), newMe, true, options.isRestricted,
                       [this, panelRef, newMe, isVST3, isVST2, callback] (const String &error, const MemoryBlock &panelExportData,
                                                                          const MemoryBlock &panelResourcesData) {
        Result res = Result::ok();
        if (error != "")
            res = Result::fail("CtrlrPanel::exportPanel failed: " + error);
        else if (panelRef == nullptr)
            res = Result::fail("User cancelled the export operation.");
        else
            res = writeInstanceData(panelRef.get(), newMe, isVST3, isVST2, panelExportData, panelResourcesData);
        if (callback)
            callback (res);
    },
                       options.nonInteractive, options.midiInputDevice, options.midiOutputDevice);
}

// The part of the export after exportPanelAsync().
const Result CtrlrLinux::writeInstanceData(CtrlrPanel *panelToWrite, const File &newMe, const bool isVST3, const bool isVST2,
                                           const MemoryBlock &panelExportData, const MemoryBlock &panelResourcesData)
{
    // Perform binary patching for VST3 AND VST2
    if (isVST3 || isVST2) {
        
        MemoryBlock binaryData;
        if (newMe.loadFileAsData(binaryData)) {
            String pluginName = panelToWrite->getProperty(Ids::name).toString();
            String pluginCode = panelToWrite->getProperty(Ids::panelInstanceUID).toString();
            String manufacturerName = panelToWrite->getProperty(Ids::panelAuthorName).toString();
            String manufacturerCode = panelToWrite->getProperty(Ids::panelInstanceManufacturerID).toString();
            // --- NEW: Retrieve the plug type from the panel properties ---
            String plugType = panelToWrite->getProperty(Ids::panelPlugType).toString();
            
            MemoryBlock pluginNameBytes = stringToFixedBytes(pluginName, 32);
            MemoryBlock pluginCodeBytes = stringToFixedBytes(pluginCode, 4);
            MemoryBlock manufacturerNameBytes = stringToFixedBytes(manufacturerName, 16);
            MemoryBlock manufacturerCodeBytes = stringToFixedBytes(manufacturerCode, 4);
            MemoryBlock plugTypeBytes = stringToFixedBytes(plugType, 16);

            // Added v8.0.100: JUCE 8 computes VST3 FUIDs from 32-bit integer constants
            // ('cTrX' / 'cTrl'), which appear in little-endian byte order in ELF binaries.
            auto reverse4Bytes = [] (const MemoryBlock &b) {
                MemoryBlock r (4, true);
                const auto *src = static_cast<const uint8 *> (b.getData());
                auto *dst = static_cast<uint8 *> (r.getData());
                dst[0] = src[3];
                dst[1] = src[2];
                dst[2] = src[1];
                dst[3] = src[0];
                return r;
            };
            
            MemoryBlock searchPluginName = hexToBytes("43 74 72 6C 72 58 20 20 20 20 20 20 20 20 20 20 20 20 20 20 20 20 20 20 20 20 20 20 20 20 20 20");
            MemoryBlock searchPluginCode = hexToBytes("63 54 72 58");
            MemoryBlock searchPluginCodeLE = hexToBytes("58 72 54 63");
            MemoryBlock searchManufacturerName = hexToBytes("43 74 72 6C 72 58 20 50 72 6F 6A 65 63 74 20 20");
            MemoryBlock searchManufacturerCode = hexToBytes("63 54 72 6C");
            MemoryBlock searchManufacturerCodeLE = hexToBytes("6C 72 54 63");
            MemoryBlock searchPlugTypeHex = hexToBytes("49 6E 73 74 72 75 6D 65 6E 74 7C 54 6F 6F 6C 73");
            
            int totalReplacements = 0;
            totalReplacements += replaceAllOccurrences(binaryData, searchPluginName, pluginNameBytes);
            totalReplacements += replaceAllOccurrences(binaryData, searchPluginCode, pluginCodeBytes);
            totalReplacements += replaceAllOccurrences(binaryData, searchPluginCodeLE, reverse4Bytes(pluginCodeBytes));
            totalReplacements += replaceAllOccurrences(binaryData, searchManufacturerName, manufacturerNameBytes);
            totalReplacements += replaceAllOccurrences(binaryData, searchManufacturerCode, manufacturerCodeBytes);
            totalReplacements += replaceAllOccurrences(binaryData, searchManufacturerCodeLE, reverse4Bytes(manufacturerCodeBytes));
            totalReplacements += replaceAllOccurrences(binaryData, searchPlugTypeHex, plugTypeBytes);
            
            _DBG("Binary patching complete: " + String(totalReplacements) + " replacements");
            
            if (!newMe.replaceWithData(binaryData.getData(), binaryData.getSize())) {
                return Result::fail("Failed to write patched binary");
            }
        }
    }
    
    // Embed data using SimpleEmbeddedDataManager
    SimpleEmbeddedDataManager dataManager(newMe.getFullPathName().toStdString());
    dataManager.initialize();
    
    if (!dataManager.writeSection(CTRLR_INTERNAL_PANEL_SECTION, panelExportData)) {
        return Result::fail("Failed to write panel data");
    }
    
    if (panelResourcesData.getSize() > 0) {
        if (!dataManager.writeSection(CTRLR_INTERNAL_RESOURCES_SECTION, panelResourcesData)) {
            return Result::fail("Failed to write resources");
        }
    }
    
    // Ensure the executable bit is set for all non-VST3 exports
    if (!isVST3) {
        if (chmod(newMe.getFullPathName().toUTF8().getAddress(),
                  S_IRUSR | S_IWUSR | S_IXUSR | S_IXOTH | S_IRGRP | S_IXGRP | S_IROTH)) {
            return Result::fail("chmod failed");
        }
    }
    
    
    // --- MINIMAL ADDITION: CREATE .DESKTOP ENTRY & EXTRACT GNOME MENU ICON ---
    if (!isVST3 && !isVST2) {
        _DBG("Entering Standalone Desktop/Icon generation pipeline...");

        const File dataDir = CtrlrInstanceExport::getUserDataDirectory();
        const String safeFileName = CtrlrInstanceExport::getInstanceFileName(panelToWrite->getProperty(Ids::name).toString());

        // 1. The icon: the panel's own (Added v8.0.100, after John Goodland's version, his v8.53) or the CtrlrX logo
        MemoryBlock svg = CtrlrInstanceExport::getPanelIconSvg(*panelToWrite);
        const bool isPanelIcon = svg.getSize() > 0;
        if (!isPanelIcon)
            svg = MemoryBlock(BinaryData::ctrlrx_logo_svg, (size_t)BinaryData::ctrlrx_logo_svgSize);

        const File iconDir = dataDir.getChildFile("icons");
        const File svgIcon = iconDir.getChildFile((isPanelIcon ? safeFileName : String("ctrlrx_logo")) + ".svg");
        const File pngIcon = svgIcon.withFileExtension(".png");

        // 2. The SVG, and a PNG for GNOME. The logo is written once, a panel's icon at every export.
        if (!iconDir.createDirectory())
            _WRN("Instance export: can't create the folder " + iconDir.getFullPathName());
        if (isPanelIcon || !svgIcon.existsAsFile())
            svgIcon.replaceWithData(svg.getData(), svg.getSize());
        if (isPanelIcon || !pngIcon.existsAsFile()) {
            const MemoryBlock png = CtrlrInstanceExport::renderIconPng(svg, 256);
            pngIcon.replaceWithData(png.getData(), png.getSize());
        }

        // 3. The .desktop launcher
        const File appsDir = dataDir.getChildFile("applications");
        appsDir.createDirectory();
        const File desktopFile = appsDir.getChildFile(safeFileName + ".desktop");

        if (!desktopFile.replaceWithText(CtrlrInstanceExport::makeDesktopEntry(panelToWrite->getProperty(Ids::name).toString(), newMe,
                                                                               pngIcon.existsAsFile() ? pngIcon : svgIcon),
                                         false, false, "\n"))
            _WRN("Instance export: can't write the launcher " + desktopFile.getFullPathName());

        chmod(desktopFile.getFullPathName().toUTF8().getAddress(),
              S_IRUSR | S_IWUSR | S_IXUSR | S_IRGRP | S_IXGRP | S_IROTH | S_IXOTH);

        // Refresh GNOME desktop database cache
        ChildProcess updateDatabase;
        if (updateDatabase.start(StringArray("update-desktop-database", appsDir.getFullPathName())))
            updateDatabase.waitForProcessToFinish(5000);
    }
    
    return Result::ok();
}

// --- Getter functions ---

const Result CtrlrLinux::getDefaultPanel(MemoryBlock& dataToWrite)
{
#ifdef DEBUG_INSTANCE
    File temp("/home/r.kubiak/devel/debug.bpanelz");
    temp.loadFileAsData(dataToWrite);
    return Result::ok();
#endif
    
    File pluginBinary = getVST3PluginPath();
    SimpleEmbeddedDataManager dataManager(pluginBinary.getFullPathName().toStdString());
    
    if (dataManager.initialize() && dataManager.readSection(CTRLR_INTERNAL_PANEL_SECTION, dataToWrite)) {
        return Result::ok();
    }
    
    return Result::fail("Failed to retrieve panel data");
}

const Result CtrlrLinux::getDefaultResources(MemoryBlock& dataToWrite)
{
    File pluginBinary = getVST3PluginPath();
    SimpleEmbeddedDataManager dataManager(pluginBinary.getFullPathName().toStdString());
    
    if (dataManager.initialize() && dataManager.readSection(CTRLR_INTERNAL_RESOURCES_SECTION, dataToWrite)) {
        return Result::ok();
    }
    
    return Result::fail("Failed to retrieve resources");
}

const Result CtrlrLinux::sendKeyPressEvent(const KeyPress &event)
{
    return ctrlr_sendKeyPressEvent(event);
}

#endif
