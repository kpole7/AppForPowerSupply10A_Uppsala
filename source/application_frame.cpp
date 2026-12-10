/// @file application_frame.cpp
///
/// Abbreviations:
///		uA = micro amperes
/// 	FSM = finite state machine
///		PSU = power supply unit (in this application it stands for the multichannel power supply unit)

#include <cassert>
#include <climits> // for PATH_MAX
#include <csignal>
#include <cstdlib>
#include <execinfo.h> // backtrace
#include <iostream>
#include <libgen.h> // for dirname
#include <string>
#include <thread>

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Double_Window.H> // to eliminate flickering
#include <FL/Fl_Menu_Bar.H>
#include <FL/Fl_PNG_Image.H>
#include <FL/Fl_Window.H>
#include <FL/fl_ask.H>

#include "compilation_time.h"
#include "gui_widgets.h"
#include "multithread_resources.h"

//=================================================================================================
// Definitions of types
//=================================================================================================

/// This is Esc-proof window (a FLTK standard window is sensitive to Esc)
class window_esc_proof : public Fl_Double_Window {
  public:
	window_esc_proof(int W, int H, const char *title) : Fl_Double_Window(W, H, title) {}
	int handle(int event) override;
};

//=================================================================================================
// Local variables
//=================================================================================================

/// This variable points to the main application window
window_esc_proof *ApplicationWindow;

/// This variable points to the menu bar widget
static Fl_Menu_Bar *MenuWidgetPtr = nullptr;

/// This variable is used to locate the configuration file
static std::string *ConfigurationFilePathPtr;

static initialization_failure_codes InitializationErrorCode;

//=================================================================================================
// Local function prototypes
//=================================================================================================

static void criticalHandler(int Signal);

static void setupCriticalSignalHandler();

static void onMainWindowCloseCallback(Fl_Widget *Widget, void *Data);

static initialization_failure_codes mainInitializations(int argc, char **argv);

static initialization_failure_codes determineVerbosity(int argc, char **argv);

static void callbackForMenuItemStatus(Fl_Widget *WidgetPtr, void *);

static void callbackForMenuItemHelp(Fl_Widget *, void *);

static initialization_failure_codes determineApplicationPath(char *Argv0);

//=================================================================================================
// The main application
//=================================================================================================

int main(int argc, char **argv) {
	setupCriticalSignalHandler();

	InitializationErrorCode = mainInitializations(argc, argv);

	// Main window of the application
	Fl::scheme("gtk+");
	ApplicationWindow = new window_esc_proof(MAIN_WINDOW_WIDTH, MAIN_WINDOW_HEIGHT, "Kwadrupole Linia Pionowa");
	ApplicationWindow->begin();
	ApplicationWindow->color(COLOR_BACKGROUND);

	ApplicationWindow->callback(onMainWindowCloseCallback); // Window close event is handled

	// Set the application window icon
	const std::string WindowIconPath = ThisApplicationDirectory + "/find-location-symbolic.png";
	Fl_PNG_Image *WindowIcon = new Fl_PNG_Image(WindowIconPath.c_str());
	if ((nullptr != WindowIcon) && (nullptr != WindowIcon->data()) && (WindowIcon->w() > 0) && (WindowIcon->h() > 0)) {
		ApplicationWindow->icon(WindowIcon);
	}
	else {
		delete WindowIcon;
	}

	// Menu
	MenuWidgetPtr = new Fl_Menu_Bar(0, 0, MAIN_WINDOW_WIDTH, MAIN_MENU_HEIGHT);
	MenuWidgetPtr->box(FL_FLAT_BOX);

	int indexOfMenuItemStatusNormal =
	    MenuWidgetPtr->add("Narzędzia/Status/Normalny", 0, callbackForMenuItemStatus, (void *)nullptr, FL_MENU_RADIO);
	MenuWidgetPtr->add("Narzędzia/Status/Szczegółowy", 0, callbackForMenuItemStatus, (void *)1, FL_MENU_RADIO);
	MenuWidgetPtr->add("Narzędzia/Status/Serwisowy", 0, callbackForMenuItemStatus, (void *)2, FL_MENU_RADIO);
	MenuWidgetPtr->add("Pomoc/Instrukcja użytkowania", 0, callbackForMenuItemHelp);

	Fl_Menu_Item *MenuItems = const_cast<Fl_Menu_Item *>(MenuWidgetPtr->menu());
	MenuWidgetPtr->setonly(&MenuItems[indexOfMenuItemStatusNormal]);
	MenuWidgetPtr->textsize(12);

	if (initialization_failure_codes::NO_FAILURE == InitializationErrorCode) {
		initializeGraphicWidgets();
	}
	else {
		initializeFailureMessageWidget();
		showFailureMessageWidget(InitializationErrorCode);
	}

	ApplicationWindow->end();
	ApplicationWindow->show();

	// Multi-threading support in FLTK; register a callback function for Fl::awake()
	Fl::lock();
	if (initialization_failure_codes::NO_FAILURE == InitializationErrorCode) {
		peripheralThreadStart();
	}

	return Fl::run();
}

//=================================================================================================
// Function definitions
//=================================================================================================

/// Overlay handle() method; it changes the behavior of the Esc key.
/// @details This method overrides the default handle() method of the FLTK window.
/// It checks for key events and specifically intercepts the Esc key press,
/// returning 1 to block the default behavior of closing the window when Esc is pressed.
int window_esc_proof::handle(int event) {
	if (event == FL_KEYDOWN) {              // Check if it is a key event
		if (Fl::event_key() == FL_Escape) { // Check if it is the Esc key
			return 1;                       // Block the default behavior
		}
	}
	return Fl_Window::handle(event); // For other events, call the default handler
}

/// This function is used to save the log file in case of SIGSEGV and so on; it is for debugging purposes.
static void criticalHandler(int Signal) {
	void *Frames[100];
	int NumberOfFrames = backtrace(Frames, 100);

	FILE *LogFileHandler = fopen("backtrace_on_crash.log", "a");
	if (nullptr != LogFileHandler) {
		time_t TimeNow = time(nullptr);
		fprintf(LogFileHandler, "\n=== Backtrace (");
		if (SIGSEGV == Signal) {
			fprintf(LogFileHandler, "signal SIGSEGV");
		}
		else if (SIGABRT == Signal) {
			fprintf(LogFileHandler, "signal SIGABRT");
		}
		else if (SIGFPE == Signal) {
			fprintf(LogFileHandler, "signal SIGFPE");
		}
		else if (SIGILL == Signal) {
			fprintf(LogFileHandler, "signal SIGILL");
		}
		else if (SIGBUS == Signal) {
			fprintf(LogFileHandler, "signal SIGBUS");
		}
		else {
			fprintf(LogFileHandler, "signal %d", Signal);
		}
		fprintf(LogFileHandler, ") at %s\n", ctime(&TimeNow));
		char **Symbols = backtrace_symbols(Frames, NumberOfFrames);
		if (nullptr != Symbols) {
			for (int i = 0; i < NumberOfFrames; i++) {
				fprintf(LogFileHandler, "%s\n", Symbols[i]);
			}
			free(reinterpret_cast<void *>(Symbols));
		}
		fclose(LogFileHandler);
	}
	signal(Signal, SIG_DFL);
	kill(getpid(), Signal);
}

// This function hooks up the function criticalHandler()
static void setupCriticalSignalHandler() {
	signal(SIGSEGV, criticalHandler);
	signal(SIGABRT, criticalHandler);
	signal(SIGFPE, criticalHandler);
	signal(SIGILL, criticalHandler);
	signal(SIGBUS, criticalHandler);
}

// This function handles the main window close event
static void onMainWindowCloseCallback(Fl_Widget *Widget, void *Data) {
	(void)Widget; // intentionally unused
	(void)Data;   // intentionally unused

	if (atomic_load_explicit(&VerboseMode, std::memory_order_acquire)) {
		std::cout << "Zamykanie aplikacji" << '\n';
	}

	if (initialization_failure_codes::NO_FAILURE == InitializationErrorCode) {
		peripheralThreadExit();
	}
	ApplicationWindow->hide(); // close the application
}

static initialization_failure_codes mainInitializations(int argc, char **argv) {
	//	initializeSerialCommunicationModule();

	initialization_failure_codes FailureCode = determineVerbosity(argc, argv);

	if (initialization_failure_codes::NO_FAILURE == FailureCode) {
		FailureCode = determineApplicationPath(argv[0]);
	}

	return FailureCode;
}

static initialization_failure_codes determineVerbosity(int argc, char **argv) {
	for (int J = 1; J < argc; J++) {
		std::string Argument = argv[J];
		if (Argument == "-v") {
			atomic_store_explicit(&VerboseMode, true, std::memory_order_release);

#if 0 // show command line for debugging purposes
            std::string Argument0 = argv[0];
        	std::cout << "Wywołanie programu: " << Argument0 << '\n';
#endif
		}
		else {
			std::cout << "Nieznany argument: " << Argument << '\n';
			return initialization_failure_codes::ERROR_COMMAND_LINE_SYNTAX;
		}
	}
	if (atomic_load_explicit(&VerboseMode, std::memory_order_acquire)) {
		std::cout << "Tryb \"verbose\"" << '\n';
	}
	return initialization_failure_codes::NO_FAILURE;
}

/// The function searches for the directory where the executable file is located
/// @return code defined in FailureCodes
static initialization_failure_codes determineApplicationPath(char *Argv0) {
	char Path[PATH_MAX];
	ConfigurationFilePathPtr = nullptr;

	if (realpath(Argv0, Path) != nullptr) {
		ThisApplicationDirectory = dirname(Path);
		ConfigurationFilePath = ThisApplicationDirectory;
		ConfigurationFilePathPtr = &ConfigurationFilePath;
		if (atomic_load_explicit(&VerboseMode, std::memory_order_acquire)) {
#if 0 // show path for debugging purposes
        	std::cout << "PATH_MAX= " << PATH_MAX << '\n';
#endif
			std::cout << " Katalog programu: " << ThisApplicationDirectory << '\n'
			          << " Data kompilacji: " << CompilationTime << '\n';
		}
	}
	else {
		std::cerr << "Nie udało się uzyskać ścieżki do programu." << '\n';
		return initialization_failure_codes::ERROR_SETTINGS_UNABLE_TO_OBTAIN_PATH;
	}
	return initialization_failure_codes::NO_FAILURE;
}

static void callbackForMenuItemStatus(Fl_Widget *WidgetPtr, void *) {
	auto *TemporaryMenu = static_cast<Fl_Menu_Bar *>(WidgetPtr);
	const Fl_Menu_Item *TemporaryMenuItem = TemporaryMenu->mvalue();
	if (nullptr == TemporaryMenuItem) {
		return;
	}

	atomic_store_explicit(&StatusLevelForGui,
	                      static_cast<uint8_t>(reinterpret_cast<intptr_t>(TemporaryMenuItem->user_data())),
	                      std::memory_order_release);
	if (atomic_load_explicit(&VerboseMode, std::memory_order_acquire)) {
		std::cout << "Opcja Status ustawiona na wartość: "
		          << (int)atomic_load_explicit(&StatusLevelForGui, std::memory_order_acquire) << '\n';
	}
}

static void callbackForMenuItemHelp(Fl_Widget *, void *) {
	const char *PdfFileName = "kwadrupole-linia-pionowa-v.2.pdf";

	std::string DisplayPdfCommand = "xdg-open \"" + ThisApplicationDirectory + "/" + std::string(PdfFileName) + "\"";

	int Result = std::system(DisplayPdfCommand.c_str());
	if (Result != 0) {
		fl_alert("Nie udało się otworzyć pliku PDF.");
	}
}
