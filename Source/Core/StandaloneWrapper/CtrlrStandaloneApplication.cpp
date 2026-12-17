#include "stdafx.h"
#include "CtrlrMacros.h"
#include "CtrlrLog.h"
#include "CtrlrStandaloneWindow.h"
#include "LinuxDpiScale.h"

#include <iostream>
#if JUCE_LINUX
 #include <cmath>
#endif

class CtrlrApplication : public JUCEApplication
{
        public:
                CtrlrApplication() : filterWindow(nullptr)
                {
                }

				// The crash alerts (here and the crash report process in initialise()) stay blocking: the
				// process is crashing, or the report process exists only to show its alert.
				static void crashHandler()
				{
					if (JUCEApplication::isStandaloneApp())
					{
						MemoryBlock mb (SystemStats::getStackBacktrace().toUTF8(), SystemStats::getStackBacktrace().length());
						File::getSpecialLocation(File::currentApplicationFile)
							.startAsProcess("--crashReport=\""
											+File::getSpecialLocation(File::currentApplicationFile).getFullPathName()
											+"\" --stackTrace=\""+mb.toBase64Encoding()
											+"\"");
					}
					else
					{
						const String stackTrace = SystemStats::getStackBacktrace();
						File crashFile (File::getSpecialLocation(File::currentApplicationFile).getFileExtension()+".crash");

						AlertWindow::showMessageBox (AlertWindow::WarningIcon,
														"Ctrlr has crashed",
														"Looks like Ctrlr has crashed, since this is not a standalone instance, we won't do anything.\
														A crash log will be written to "+crashFile.getFullPathName()
														+"\n\n"+stackTrace);

						crashFile.replaceWithText ("Ctrlr crash at: "+Time::getCurrentTime().toString(true, true, true, true) + "\nStack trace:\n"+stackTrace);
					}
				}

				const StringArray getParameters(const String &cli)
				{
					StringArray tokens;
					StringArray ret;
					tokens.addTokens (cli, " ", "\'\"");

					for (int i=0; i<tokens.size(); i++)
					{
						ret.add (tokens[i].fromFirstOccurrenceOf ("--", false, false).upToFirstOccurrenceOf("=", false, true));
					}

					return (ret);
				}

				const StringArray getParameterValues(const String &cli)
				{
					StringArray tokens;
					StringArray ret;
					tokens.addTokens (cli, " ", "\'\"");

					for (int i=0; i<tokens.size(); i++)
					{
						ret.add (tokens[i].fromFirstOccurrenceOf ("=", false, false).unquoted().trim());
					}

					return (ret);
				}

                void initialise(const String& commandLineParameters)
                {
					Logger::writeToLog("CTRLR:initialise params \""+commandLineParameters+"\"");

#if JUCE_LINUX
					const double linuxScale = ctrlrx_get_linux_scale_factor();
					if (std::abs(linuxScale - 1.0) > 0.001)
						Desktop::getInstance().setGlobalScaleFactor((float)linuxScale);

					Logger::writeToLog("CTRLR:linux scale factor \"" + String(linuxScale, 3) + "\"");
#endif

					{
						bool setcrashhandler = true;
						if (!commandLineParameters.isEmpty())
						{
							String stackTrace = "?";
							StringArray parameters		= getParameters(commandLineParameters);
							StringArray parameterValues	= getParameterValues(commandLineParameters);

							if (parameters.contains("crashReport"))
							{
								File crashReportForExec(parameterValues[parameters.indexOf("crashReport")]);
								File crashReportFile(crashReportForExec.withFileExtension(crashReportForExec.getFileExtension()+".crash"));
								AlertWindow crashReport("Ctrlr has crashed", "This is a crash indicator, it means that Ctrlr has crashed for some reason. Some crash information will be written to: "+crashReportFile.getFullPathName(), AlertWindow::WarningIcon);

								if (parameters.contains("stackTrace"))
								{
									if (!parameterValues[parameters.indexOf("stackTrace")].isEmpty())
									{
										MemoryBlock mb;
										mb.fromBase64Encoding(parameterValues[parameters.indexOf("stackTrace")]);
										stackTrace = mb.toString();
										crashReport.addTextBlock (stackTrace);
									}
								}
								crashReport.addButton ("OK", 1, KeyPress (KeyPress::returnKey));
								crashReport.runModalLoop();

								crashReportFile.replaceWithText ("Ctrlr crash at: "+Time::getCurrentTime().toString(true, true, true, true) + "\nStack trace:\n"+stackTrace);

								JUCEApplication::quit();
								return;
							}
						}
						// Set the crash handler only, if no crash is reported.
						if (setcrashhandler)
							SystemStats::setApplicationCrashHandler ((juce::SystemStats::CrashHandlerFunction) &CtrlrApplication::crashHandler);
					}

					CtrlrExportOptions exportOptions;
					String panelArg;
					String cliError;
					bool showHelp = false;
					bool endOfOptions = false;
					const StringArray argv = JUCEApplicationBase::getCommandLineParameterArray();

					auto takeOptionValue = [&] (int &idx, const String &arg, const String &prefix, String &out) -> bool
					{
						if (arg == prefix)
						{
							if (idx + 1 >= argv.size())
							{
								cliError = "Missing value for " + prefix;
								return true;
							}
							out = argv[++idx].unquoted();
							return true;
						}
						if (arg.startsWith (prefix + "="))
						{
							out = arg.fromFirstOccurrenceOf ("=", false, false).unquoted();
							return true;
						}
						return false;
					};

					String exportOutputArg, exportTemplateArg;
					for (int i = 0; i < argv.size() && cliError.isEmpty(); ++i)
					{
						const String arg = argv[i].unquoted();
						if (arg.isEmpty())
							continue;

						if (!endOfOptions && arg == "--")
						{
							endOfOptions = true;
							continue;
						}

						if (!endOfOptions && (arg == "-h" || arg == "--help"))
						{
							showHelp = true;
							continue;
						}

						if (!endOfOptions && arg == "--export-unrestricted")
						{
							exportOptions.isRestricted = false;
							continue;
						}

						if (!endOfOptions
							&& (takeOptionValue (i, arg, "--export-instance", exportOutputArg)
								|| takeOptionValue (i, arg, "--export-vst3", exportOutputArg)
								|| takeOptionValue (i, arg, "--export-template", exportTemplateArg)
								|| takeOptionValue (i, arg, "--export-midi-input", exportOptions.midiInputDevice)
								|| takeOptionValue (i, arg, "--export-midi-output", exportOptions.midiOutputDevice)
								|| takeOptionValue (i, arg, "--panel", panelArg)))
						{
							continue;
						}

						if (!endOfOptions && arg.startsWith ("--export-"))
						{
							cliError = "Unknown export option: " + arg;
							break;
						}

						if (!endOfOptions && arg.startsWith ("-psn_"))
							continue;

						if (!endOfOptions && arg.startsWith ("--"))
							continue;

						if (panelArg.isEmpty())
							panelArg = arg;
					}

					if (showHelp)
					{
						std::cout
							<< "Usage: CtrlrX [options] [panel-file]\n"
							<< "  --panel=<file>               Panel file (.panel, .bpanel, .bpanelz) to open\n"
							<< "  --export-instance=<path>     Export opened panel as an instance and exit\n"
							<< "  --export-vst3=<bundle.vst3>  Alias for --export-instance when exporting a VST3 bundle\n"
							<< "  --export-template=<path>     Template .vst3 bundle or binary to clone on export\n"
							<< "  --export-midi-input=<name>   Keep the named MIDI input port in the exported panel\n"
							<< "  --export-midi-output=<name>  Keep the named MIDI output port in the exported panel\n"
							<< "  --export-unrestricted        Export an unrestricted instance (default: restricted)\n"
							<< "  -h, --help                   Show this help\n";
						JUCEApplication::quit();
						return;
					}

					if (cliError.isNotEmpty())
					{
						std::cerr << "EXPORT FAILED: " << cliError << std::endl;
						setApplicationReturnValue (2);
						JUCEApplication::quit();
						return;
					}

					const auto resolveCliPath = [] (const String &raw) -> File
					{
						return File::getCurrentWorkingDirectory().getChildFile (raw);
					};

					if (exportOutputArg.isNotEmpty())
					{
						exportOptions.nonInteractive = true;
						exportOptions.outputFile = resolveCliPath (exportOutputArg);
						if (exportTemplateArg.isNotEmpty())
							exportOptions.templateFile = resolveCliPath (exportTemplateArg);

						if (panelArg.isEmpty())
						{
							std::cerr << "EXPORT FAILED: No panel file specified" << std::endl;
							setApplicationReturnValue (2);
							JUCEApplication::quit();
							return;
						}

						filterWindow = new CtrlrStandaloneWindow (ProjectInfo::projectName + String("/") + ProjectInfo::versionString,
						                                          Colours::lightgrey,
						                                          false);
						filterWindow->exportFromCli (resolveCliPath (panelArg), exportOptions, [this] (juce::Result res)
						{
							if (res.wasOk())
							{
								std::cerr << "EXPORT OK" << std::endl;
								setApplicationReturnValue (0);
							}
							else
							{
								std::cerr << "EXPORT FAILED: " << res.getErrorMessage() << std::endl;
								setApplicationReturnValue (1);
							}
							JUCEApplication::quit();
						});
						return;
					}

					filterWindow = new CtrlrStandaloneWindow (ProjectInfo::projectName + String("/") + ProjectInfo::versionString, Colours::lightgrey);

					if (panelArg.isNotEmpty())
						filterWindow->openFileFromCli (resolveCliPath (panelArg));
					else if (File::isAbsolutePath(commandLineParameters.unquoted()))
						filterWindow->openFileFromCli (File(commandLineParameters.unquoted()));
                }

                void shutdown()
                {
					if (filterWindow)
					{
                        deleteAndZero (filterWindow);
					}
                }

                const String getApplicationName()
                {
                        return (ProjectInfo::projectName);
                }

                const String getApplicationVersion()
                {
					return (ProjectInfo::versionString);
                }

                void unhandledException (const std::exception *e, const String &sourceFilename, int lineNumber)
                {
                    _DBG("CtrlrApplication::unhandledException");
                    _DBG("\tfile: "+sourceFilename+":"+_STR(lineNumber));
                    _DBG("\t"+_STR(e->what()));
                }
        private:
                CtrlrStandaloneWindow *filterWindow;
};
START_JUCE_APPLICATION (CtrlrApplication)
