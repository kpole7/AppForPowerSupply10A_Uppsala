/// @file gui_widgets.cpp

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <memory>
#include <random> // temporary; TODO: remove
#include <string>

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Double_Window.H> // to eliminate flickering
#include <FL/Fl_Group.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_PNG_Image.H>
#include <FL/Fl_Text_Display.H>
#include <FL/Fl_Widget.H>
#include <FL/Fl_Window.H>
#include <FL/fl_draw.H>

#include "compilation_time.h"
#include "gui_widgets.h"
#include "multithread_resources.h"

//=================================================================================================
// Preprocessor directives
//=================================================================================================

#define COMMUNICATION_QUALITY_THRESHOLD 60

#define SEPARATOR_COLOR 0x2A

#define VALID_INPUT_COLOR FL_WHITE
#define INVALID_INPUT_COLOR FL_YELLOW

//=================================================================================================
// Widgets
//=================================================================================================

/// A text input widget for editing setpoint values with validation.
/// Displays decimal format (e.g., "-4.56") representing hundredths (e.g., -456).
/// Background turns yellow on invalid input, white on valid input.
class setpoint_input_widget : public Fl_Input {
  private:
	uint8_t SetpointNumber{};
	int16_t LastValidValue{0};
	std::string LastValidText;
	bool IsFocused{false};
	bool IsBeingEdited{false};

	static bool isValidNumber(const char *Text, double &OutValue);
	static void inputChangeCallback(Fl_Widget *Widget, void *Data);

  public:
	setpoint_input_widget(int X, int Y, int W, int H, uint8_t SetpointNum);
	void updateReceivedSetpoint();
	int handle(int Event) override;
	bool isFocused() const { return IsFocused; }
	static void restorePreviousValue(Fl_Widget *Widget, void *Data);
	static void inputEnterCallback(Fl_Widget *Widget, void *Data);
	static void inputEscapeCallback(Fl_Widget *Widget, void *Data);
	bool isBeingEdited() const { return IsBeingEdited; }

	friend class setpoint_adjustment_group;
};

class focus_tracking_button : public Fl_Button {
  private:
	bool IsFocused{false};

  public:
	focus_tracking_button(int X, int Y, int W, int H, const char *Label = nullptr) : Fl_Button(X, Y, W, H, Label) {}
	int handle(int Event) override;
	bool isFocused() const { return IsFocused; }
};

enum class indicator_light_state : uint8_t { OFF = 0, DIM = 1, ON = 2, UNDEFINED = 3 };

/// Indicator lamp: a colored circle with a dark gray outline
class power_indicator : public Fl_Widget {
  private:
	indicator_light_state State{indicator_light_state::UNDEFINED};
	bool Active{true};

  protected:
	void draw() override;

  public:
	power_indicator(int X, int Y, int W, int H, const char *Label = nullptr);

	[[nodiscard]] indicator_light_state getState() const { return State; }

	/// Sets the color of the indicator: OFF (green), DIM (dim orange), or ON (bright red)
	void setState(indicator_light_state NewState);
	void activate();
	void deactivate();
};

class power_contactor_group : public Fl_Group {
  public:
	power_contactor_group(int X, int Y, int W, int H);
	void activate();
	void deactivate();

  private:
	Fl_Box *SeparatorPtr;
	Fl_Box *TitlePtr;
	power_indicator *IndicatorPtr;
	Fl_Box *StateDescriptionPtr;
	Fl_Button *ControlButtonPtr;

	void setIndicatorState(indicator_light_state NewState);
	void setStateDescriptionText(const char *Description);
	void setButtonActivity(bool Active);
	void setButtonLabel(const char *Label);

	friend void refreshGui(void *Data);
	friend void refreshGuiNormal();
};

/// Setpoint adjustment widget group: displays setpoint value and provides adjustment buttons
class setpoint_adjustment_group : public Fl_Group {
  private:
	uint8_t SetpointNumber; // 1 or 2 to identify which setpoint to control

	Fl_Box *SeparatorPtr;
	Fl_Box *TitlePtr;

	Fl_Box *SetpointDescriptionPtr;
	setpoint_input_widget *InputWidgetPtr;
	Fl_Box *UnitLabel1;
	focus_tracking_button *AcceptButtonPtr;
	focus_tracking_button *CancelButtonPtr;

	Fl_Box *ValueDescriptionPtr;
	Fl_Box *ValueDisplayPtr;
	Fl_Box *UnitLabel2;

	Fl_Button *Button_Plus1Ptr;
	Fl_Button *Button_Plus01Ptr;
	Fl_Button *Button_Minus01Ptr;
	Fl_Button *Button_Minus1Ptr;

	Fl_Box *ServiceSetpointInfoPtr;

	void updateReceivedSetpoint();

  public:
	setpoint_adjustment_group(int X, int Y, int W, int H, uint8_t SetpointNumber);
	void setTitle(const char *Title);

	[[nodiscard]] uint8_t getSetpointNumber() const { return SetpointNumber; }
	void activateButtons();
	void deactivateButtons();
	bool areFocusedInputWidgets() const;
	bool isSetpointBeingEdited() const { return InputWidgetPtr->isBeingEdited(); }

	friend void refreshGui(void *Data);
	friend void refreshGuiNormal();

	friend void acceptButtonCallback(Fl_Widget *Widget, void *Data);
	friend void cancelButtonCallback(Fl_Widget *Widget, void *Data);
};

class status_bar_group_on_error : public Fl_Group {
  public:
	status_bar_group_on_error(int X, int Y, int W, int H);

  private:
	Fl_Box *FramePtr;
	Fl_Box *CommunicationErrorMessagePtr;

	friend void refreshGui(void *Data);
	friend void refreshGuiNormal();
};

class status_bar_group_normal : public Fl_Group {
  public:
	status_bar_group_normal(int X, int Y, int W, int H);

  private:
	Fl_Box *SeparatorPtr;
	Fl_Box *NormalMessagePtr;

	friend void refreshGui(void *Data);
	friend void refreshGuiNormal();
};

//=================================================================================================
// Local constants
//=================================================================================================

static const char *UsartFailureTextsPtr[] = {
    "NoError",
    "UsartDeviceNotFound", // port manipulation error
    "OpenFailed",          // port manipulation error
    "SelectFailed",        // port manipulation error
    "ReadFailed",          // port manipulation error
    "WriteFailed",         // port manipulation error
    "InternalError",       // internal error within the usart_master module
};

#define USART_FAILURE_TEXTS_COUNT (sizeof(UsartFailureTextsPtr) / sizeof(UsartFailureTextsPtr[0]))

static const char *InitializationFailureTextsPtr[] = {"No failure",
                                                      "Command line syntax error",
                                                      "Unable to obtain settings path",
                                                      "Unable to open settings file",
                                                      "Port name not found in settings",
                                                      "Redundant port name in settings",
                                                      "Device time stamp mismatch",
                                                      "Another error"};

#define INITIALIZATION_FAILURE_TEXTS_COUNT                                                                             \
	(sizeof(InitializationFailureTextsPtr) / sizeof(InitializationFailureTextsPtr[0]))

//=================================================================================================
// Local variables
//=================================================================================================

static Fl_Box *FailureMessagePtr;

static power_contactor_group *PowerContactorGroupPtr;
static setpoint_adjustment_group *SetpointGroup1Ptr;
static setpoint_adjustment_group *SetpointGroup2Ptr;
static status_bar_group_on_error *StatusBarCommunicationErrorPtr;
static status_bar_group_normal *StatusBarNormalPtr;

static Fl_Box *ServiceInformationPtr;

//=================================================================================================
// Local function prototypes
//=================================================================================================

static void powerButtonCallback(Fl_Widget *Widget, void *Data);
void refreshGuiNormal();
void refreshGuiOnCriticalError();
void refreshGuiOnCommunicationError();
static void trimToLimits(int16_t &Value);
static void exportNewSetpoint(uint8_t SetpointIndex, int16_t Growth);
void acceptButtonCallback(Fl_Widget *Widget, void *Data);
void cancelButtonCallback(Fl_Widget *Widget, void *Data);
static void buttonPlusOneCallback(Fl_Widget *Widget, void *Data);
static void buttonPlusTenthCallback(Fl_Widget *Widget, void *Data);
static void buttonMinusTenthCallback(Fl_Widget *Widget, void *Data);
static void buttonMinusOneCallback(Fl_Widget *Widget, void *Data);

//=================================================================================================
// Function definitions
//=================================================================================================

//.................................................................................................
// The implementation of the setpoint_input_widget class
//.................................................................................................

bool setpoint_input_widget::isValidNumber(const char *Text, double &OutValue) {
	if (Text == nullptr || Text[0] == '\0') {
		return false;
	}

	char *EndPtr = nullptr;
	double Value = std::strtod(Text, &EndPtr);

	// Check if the entire string was successfully parsed
	if (EndPtr == Text || *EndPtr != '\0') {
		return false;
	}

	// Check if value is in valid range: -10.00 to 10.00
	if (Value < -10.0 || Value > 10.0) {
		return false;
	}

	OutValue = Value;
	return true;
}

void setpoint_input_widget::inputChangeCallback(Fl_Widget *Widget, void *Data) {
	setpoint_input_widget *pThis = static_cast<setpoint_input_widget *>(Widget);
	(void)Data;

	pThis->IsBeingEdited = true;

	double Value;
	bool IsValid = isValidNumber(pThis->value(), Value);

	if (IsValid) {
		pThis->color(VALID_INPUT_COLOR);
	}
	else {
		pThis->color(INVALID_INPUT_COLOR);
	}
	pThis->redraw();
}

void setpoint_input_widget::restorePreviousValue(Fl_Widget *Widget, void *Data) {
	setpoint_input_widget *pThis = static_cast<setpoint_input_widget *>(Widget);
	(void)Data;

	pThis->value(pThis->LastValidText.c_str());
	pThis->color(VALID_INPUT_COLOR);
	pThis->IsBeingEdited = false;
}

void setpoint_input_widget::inputEnterCallback(Fl_Widget *Widget, void *Data) {
	setpoint_input_widget *pThis = static_cast<setpoint_input_widget *>(Widget);
	(void)Data;

	double Value;
	bool IsValid = isValidNumber(pThis->value(), Value);

	if (IsValid) {
		// Convert to integer (hundredths)
		int16_t NewSetpoint = static_cast<int16_t>(Value * 100.0);

		// Store the valid value for potential restore
		pThis->LastValidValue = NewSetpoint;

		char buffer[20];
		std::snprintf(buffer, sizeof(buffer), "%.2f", Value);
		pThis->LastValidText = buffer;

		// Execute action similar to exportNewSetpoint but without multiclick handling
		if (pThis->SetpointNumber == 1) {
			trimToLimits(NewSetpoint);
			atomic_store_explicit(&ValueToBeSentSetpoint1, NewSetpoint, std::memory_order_release);
			atomic_store_explicit(&CommandToBeSentSetpoint1, true, std::memory_order_release);
			atomic_store_explicit(&IsFreshReceivedSetpoint1, false, std::memory_order_release);
		}
		else {
			trimToLimits(NewSetpoint);
			atomic_store_explicit(&ValueToBeSentSetpoint2, NewSetpoint, std::memory_order_release);
			atomic_store_explicit(&CommandToBeSentSetpoint2, true, std::memory_order_release);
			atomic_store_explicit(&IsFreshReceivedSetpoint2, false, std::memory_order_release);
		}
	}
	pThis->value(pThis->LastValidText.c_str());
	pThis->color(VALID_INPUT_COLOR);
	pThis->redraw();

	pThis->IsBeingEdited = false;
}

void setpoint_input_widget::inputEscapeCallback(Fl_Widget *Widget, void *Data) {
	setpoint_input_widget *pThis = static_cast<setpoint_input_widget *>(Widget);
	(void)Data;

	restorePreviousValue(pThis, nullptr);
}

setpoint_input_widget::setpoint_input_widget(int X, int Y, int W, int H, uint8_t SetpointNum)
    : Fl_Input(X, Y, W, H), SetpointNumber(SetpointNum), LastValidText("0.00") {
	box(FL_DOWN_BOX);
	textfont(FL_COURIER);
	textsize(22);
	textcolor(FL_BLACK);

	when(FL_WHEN_CHANGED | FL_WHEN_ENTER_KEY);
	callback(inputChangeCallback);

	updateReceivedSetpoint();
}

int setpoint_input_widget::handle(int Event) {
	int EventKey = Fl::event_key();

#if 0 // show info for event handling
	const char *EventNamesPtr[] = {"FL_NO_EVENT",  "FL_PUSH",     "FL_RELEASE",   "FL_ENTER",          "FL_LEAVE",
	                               "FL_DRAG",      "FL_FOCUS",    "FL_UNFOCUS",   "FL_KEYDOWN",        "FL_KEYUP",
	                               "FL_CLOSE",     "FL_MOVE",     "FL_SHORTCUT",  "FL_DEACTIVATE",     "FL_ACTIVATE",
	                               "FL_HIDE",      "FL_SHOW",     "FL_PASTE",     "FL_SELECTIONCLEAR", "FL_MOUSEWHEEL",
	                               "FL_DND_ENTER", "FL_DND_DRAG", "FL_DND_LEAVE", "FL_DND_RELEASE",    "???"};
	int EventNamesCount = sizeof(EventNamesPtr) / sizeof(EventNamesPtr[0]);
	int EventNameIndex = (Event < EventNamesCount) ? Event : EventNamesCount - 1;

	bool ShowDebuggingInfo = true;
	if ((FL_NO_EVENT == Event) || (FL_MOVE == Event) || (FL_LEAVE == Event) || (FL_DRAG == Event) || (FL_KEYUP == Event) ||
	    ((FL_ENTER == Event) && (0 == EventKey)) || ((FL_ENTER == Event) && (0 == EventKey))) {
		ShowDebuggingInfo = false;
	}

	int SetpointNumber = static_cast<int>(this->SetpointNumber);

	if (ShowDebuggingInfo) {
		std::cout << "Input " << SetpointNumber << " event: " << EventNamesPtr[EventNameIndex] << "  key: " << std::hex
		          << EventKey << std::dec << '\n';
	}
#endif

	if (Event == FL_KEYDOWN) {
		if (EventKey == FL_Enter) {
			inputEnterCallback(this, nullptr);
			return 1;
		}
		// Handle Escape key to restore previous value
		if (FL_Escape == EventKey) {
			restorePreviousValue(this, nullptr);
			return 1;
		}
	}

	// Handle unfocus event to restore previous value
	if (FL_UNFOCUS == Event) {
		IsFocused = false;
		return 1;
	}

	if (FL_FOCUS == Event) {
		IsFocused = true;
		return 1;
	}

	return Fl_Input::handle(Event);
}

void setpoint_input_widget::updateReceivedSetpoint() {
	static char Buffer[16];

	int16_t CurrentValue;
	if (SetpointNumber == 1) {
		CurrentValue = atomic_load_explicit(&ReceivedSetpoint1, std::memory_order_acquire);
	}
	else {
		CurrentValue = atomic_load_explicit(&ReceivedSetpoint2, std::memory_order_acquire);
	}

	LastValidValue = CurrentValue;
	double DisplayValue = static_cast<double>(CurrentValue) / 100.0;
	snprintf(Buffer, sizeof(Buffer), "%.2f", DisplayValue);
	LastValidText = Buffer;
	value(Buffer);
	color(VALID_INPUT_COLOR);
	redraw();
}

int focus_tracking_button::handle(int Event) {
	if (FL_UNFOCUS == Event) {
		IsFocused = false;
		return 1;
	}

	if (FL_FOCUS == Event) {
		IsFocused = true;
		return 1;
	}

	return Fl_Button::handle(Event); // For other events, call the default handler
}

//.................................................................................................
// The implementation of the power_contactor_group class
//.................................................................................................

power_contactor_group::power_contactor_group(int X, int Y, int W, int H) : Fl_Group(X, Y, W, H) {
	SeparatorPtr = new Fl_Box(X, Y, W, 1);
	SeparatorPtr->box(FL_FLAT_BOX);
	SeparatorPtr->color(SEPARATOR_COLOR);

	TitlePtr = new Fl_Box(X, Y + 1, W, 20, "Stycznik mocy");
	TitlePtr->labelfont(FL_HELVETICA);
	TitlePtr->labelsize(16);
	TitlePtr->labelcolor(FL_BLACK);
	TitlePtr->align(FL_ALIGN_CENTER | FL_ALIGN_INSIDE);

	IndicatorPtr = new power_indicator(X + 100 - 46 / 2, Y + H / 3, 46, 46);

	StateDescriptionPtr = new Fl_Box(X + 100 - 150 / 2, Y + 2 * (H / 3) + H / 15, 150, 20, "");
	StateDescriptionPtr->labelfont(FL_HELVETICA);
	StateDescriptionPtr->labelsize(12);
	StateDescriptionPtr->labelcolor(FL_BLACK);
	StateDescriptionPtr->align(FL_ALIGN_CENTER | FL_ALIGN_INSIDE);
#if 0 // show state description box for debugging purposes
	StateDescriptionPtr->box(FL_FLAT_BOX);
	StateDescriptionPtr->color(FL_GRAY);
#endif

	ControlButtonPtr = new Fl_Button(X + 180, Y + H / 3 + H / 29, 90, 34, "");
	ControlButtonPtr->callback(powerButtonCallback);

	ServiceInformationPtr = new Fl_Box(X + (3 * W) / 4, Y + 2, W / 4, H - 3, "");
	ServiceInformationPtr->hide();
#if 0 // show service info box for debugging purposes
	ServiceInformationPtr->box(FL_FLAT_BOX);
	ServiceInformationPtr->color(FL_GRAY);
#endif
	ServiceInformationPtr->labelfont(FL_HELVETICA);
	ServiceInformationPtr->labelsize(9);
	ServiceInformationPtr->labelcolor(FL_BLACK);
	ServiceInformationPtr->align(FL_ALIGN_TOP_LEFT | FL_ALIGN_INSIDE);

	end();
}

void power_contactor_group::activate() {
	Fl_Group::activate();
	IndicatorPtr->activate();
}

void power_contactor_group::deactivate() {
	Fl_Group::deactivate();
	IndicatorPtr->deactivate();
}

void power_contactor_group::setIndicatorState(indicator_light_state NewState) {
	if (IndicatorPtr->getState() != NewState) {
		IndicatorPtr->setState(NewState);
		IndicatorPtr->redraw();
	}
}

void power_contactor_group::setStateDescriptionText(const char *Description) {
	StateDescriptionPtr->label(Description);
}

void power_contactor_group::setButtonActivity(bool Active) {
	if (Active) {
		ControlButtonPtr->activate();
		return;
	}
	ControlButtonPtr->deactivate();
}

void power_contactor_group::setButtonLabel(const char *Label) { ControlButtonPtr->label(Label); }

/// @brief Callback function for the power button. Toggles between CommandToBeSentPowerOn and CommandToBeSentPowerOff.
static void powerButtonCallback(Fl_Widget *Widget, void *Data) {
	(void)Widget;
	(void)Data;

	// Get current power state
	main_power_state CurrentState = atomic_load_explicit(&ReceivedMainPowerState, std::memory_order_acquire);
#if 0 // signal power button press for debugging purposes
	std::cout << "--------------Power button pressed, current state: " << static_cast<int>(CurrentState) << "\n";
#endif
	// Toggle power command based on current state
	if (CurrentState == main_power_state::OFF) {
		atomic_store_explicit(&CommandToBeSentPowerOn, true, std::memory_order_release);
	}
	else if (CurrentState == main_power_state::ON) {
		atomic_store_explicit(&CommandToBeSentPowerOff, true, std::memory_order_release);
	}
	else {
		// Do nothing
	}
}

//.................................................................................................
// setpoint_adjustment_group implementation
//.................................................................................................

setpoint_adjustment_group::setpoint_adjustment_group(int X, int Y, int W, int H, uint8_t SetpointNumber)
    : Fl_Group(X, Y, W, H), SetpointNumber(SetpointNumber) {
	const int ValueDisplayWidth = 90;
	const int AmpereLabelWidth = 25;
	const int ButtonWidth = 50;
	const int ButtonHeight = 20;
	const int ButtonSpacing = 2;
	const int TotalButtonHeight = (ButtonHeight + ButtonSpacing) * 4;
	const int VerticalCenterPadding = (H - TotalButtonHeight) / 2;
	const int TitleHeight = 20;
	const int TitleSpacing = 5;
	const int TitleSpace = 16;

	// Separator line at the top of the group
	SeparatorPtr = new Fl_Box(X, Y, W, 1);
	SeparatorPtr->box(FL_FLAT_BOX);
	SeparatorPtr->color(SEPARATOR_COLOR);

	// Title at the top of the group
	TitlePtr = new Fl_Box(X, Y + TitleSpacing, W, TitleHeight);
	TitlePtr->box(FL_FLAT_BOX);
	TitlePtr->labelfont(FL_HELVETICA);
	TitlePtr->labelsize(16);
	TitlePtr->labelcolor(FL_BLACK);
	TitlePtr->color(COLOR_BACKGROUND);
	TitlePtr->align(FL_ALIGN_CENTER | FL_ALIGN_INSIDE);

	SetpointDescriptionPtr = new Fl_Box(X, Y + 51, 85, 34, "Wartość\nzadana");
	SetpointDescriptionPtr->box(FL_NO_BOX);
	SetpointDescriptionPtr->labelfont(FL_HELVETICA);
	SetpointDescriptionPtr->labelsize(12);
	SetpointDescriptionPtr->labelcolor(FL_BLACK);
	SetpointDescriptionPtr->align(FL_ALIGN_RIGHT | FL_ALIGN_INSIDE);

	// Input widget for direct setpoint editing (placed above ValueDescriptionPtr)
	InputWidgetPtr = new setpoint_input_widget(X + 90, Y + 51, ValueDisplayWidth, 34, SetpointNumber);

	// Label "A" (Amperes)
	UnitLabel1 = new Fl_Box(X + 90 + ValueDisplayWidth, Y + 57, AmpereLabelWidth, 20, "A");
	UnitLabel1->labelfont(FL_COURIER);
	UnitLabel1->labelsize(22);
	UnitLabel1->labelcolor(FL_BLACK);
	UnitLabel1->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);

	// Checkmark button to the right of UnitLabel1
	AcceptButtonPtr = new focus_tracking_button(X + 90 + ValueDisplayWidth + AmpereLabelWidth + 5, Y + 54, 25, 25, "✔");
	AcceptButtonPtr->hide();
	AcceptButtonPtr->labelfont(FL_COURIER_BOLD);
	AcceptButtonPtr->labelsize(22);
	AcceptButtonPtr->labelcolor(fl_rgb_color(0x00, 0x91, 0x00));
	AcceptButtonPtr->box(FL_UP_BOX);
	AcceptButtonPtr->callback(acceptButtonCallback, this);

	CancelButtonPtr = new focus_tracking_button(X + 90 + ValueDisplayWidth + AmpereLabelWidth + 5 + 30, Y + 54, 25, 25, "✖");
	CancelButtonPtr->hide();
	CancelButtonPtr->labelfont(FL_COURIER_BOLD);
	CancelButtonPtr->labelsize(22);
	CancelButtonPtr->labelcolor(fl_rgb_color(0x91, 0x00, 0x00));
	CancelButtonPtr->box(FL_UP_BOX);
	CancelButtonPtr->callback(cancelButtonCallback, this);

	ValueDescriptionPtr = new Fl_Box(X, Y + 95, 85, 34, "Wartość\nodczytana");
	ValueDescriptionPtr->box(FL_NO_BOX);
	ValueDescriptionPtr->labelfont(FL_HELVETICA);
	ValueDescriptionPtr->labelsize(12);
	ValueDescriptionPtr->labelcolor(FL_BLACK);
	ValueDescriptionPtr->align(FL_ALIGN_RIGHT | FL_ALIGN_INSIDE);

	// Left side: value display box
	ValueDisplayPtr = new Fl_Box(X + 90, Y + 95, ValueDisplayWidth, 34, "");
	ValueDisplayPtr->box(FL_DOWN_BOX);
	ValueDisplayPtr->labelfont(FL_COURIER_BOLD);
	ValueDisplayPtr->labelsize(22);
	ValueDisplayPtr->labelcolor(FL_BLACK);
	ValueDisplayPtr->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
	ValueDisplayPtr->color(FL_LIGHT2);

	UnitLabel2 = new Fl_Box(X + 90 + ValueDisplayWidth, Y + 101, AmpereLabelWidth, 20, "A");
	UnitLabel2->labelfont(FL_COURIER);
	UnitLabel2->labelsize(22);
	UnitLabel2->labelcolor(FL_BLACK);
	UnitLabel2->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);

	// buttons arranged vertically
	int ButtonGroupStartX = X + ValueDisplayWidth + AmpereLabelWidth + 185;
	int ButtonGroupStartY = Y + VerticalCenterPadding + TitleSpace;

	Button_Plus1Ptr = new Fl_Button(ButtonGroupStartX, ButtonGroupStartY, ButtonWidth, ButtonHeight, "+1");
	Button_Plus1Ptr->labelfont(FL_COURIER);
	Button_Plus1Ptr->labelsize(12);
	Button_Plus1Ptr->callback(buttonPlusOneCallback, this);

	Button_Plus01Ptr = new Fl_Button(ButtonGroupStartX, ButtonGroupStartY + ButtonHeight + ButtonSpacing, ButtonWidth,
	                                 ButtonHeight, "+0.1");
	Button_Plus01Ptr->labelfont(FL_COURIER);
	Button_Plus01Ptr->labelsize(12);
	Button_Plus01Ptr->callback(buttonPlusTenthCallback, this);

	Button_Minus01Ptr = new Fl_Button(ButtonGroupStartX, ButtonGroupStartY + 2 * (ButtonHeight + ButtonSpacing),
	                                  ButtonWidth, ButtonHeight, "-0.1");
	Button_Minus01Ptr->labelfont(FL_COURIER);
	Button_Minus01Ptr->labelsize(12);
	Button_Minus01Ptr->callback(buttonMinusTenthCallback, this);

	Button_Minus1Ptr = new Fl_Button(ButtonGroupStartX, ButtonGroupStartY + 3 * (ButtonHeight + ButtonSpacing),
	                                 ButtonWidth, ButtonHeight, "-1");
	Button_Minus1Ptr->labelfont(FL_COURIER);
	Button_Minus1Ptr->labelsize(12);
	Button_Minus1Ptr->callback(buttonMinusOneCallback, this);

	ServiceSetpointInfoPtr = new Fl_Box(X + 210, Y + 95, 75, 34, "");
	ServiceSetpointInfoPtr->box(FL_NO_BOX);
#if 0 // show setpoint border
	ServiceSetpointInfoPtr->box(FL_FLAT_BOX);
#endif
	ServiceSetpointInfoPtr->labelfont(FL_COURIER);
	ServiceSetpointInfoPtr->labelsize(9);
	ServiceSetpointInfoPtr->labelcolor(FL_BLACK);
	ServiceSetpointInfoPtr->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
	ServiceSetpointInfoPtr->hide();

	end();
	updateReceivedSetpoint();
}

void setpoint_adjustment_group::activateButtons() {
	Button_Plus1Ptr->activate();
	Button_Plus01Ptr->activate();
	Button_Minus01Ptr->activate();
	Button_Minus1Ptr->activate();
	InputWidgetPtr->activate();
}

void setpoint_adjustment_group::deactivateButtons() {
	Button_Plus1Ptr->deactivate();
	Button_Plus01Ptr->deactivate();
	Button_Minus01Ptr->deactivate();
	Button_Minus1Ptr->deactivate();
	InputWidgetPtr->deactivate();
}

bool setpoint_adjustment_group::areFocusedInputWidgets() const {
	return InputWidgetPtr->isFocused() || AcceptButtonPtr->isFocused() ||
	       CancelButtonPtr->isFocused();
}

void setpoint_adjustment_group::setTitle(const char *Title) {
	TitlePtr->label(Title);
	TitlePtr->redraw();
}

void setpoint_adjustment_group::updateReceivedSetpoint() {
	static char Buffer[100];

	int16_t CurrentValue;
	if (SetpointNumber == 1) {
		CurrentValue = atomic_load_explicit(&ReceivedSetpoint1, std::memory_order_acquire);
	}
	else {
		CurrentValue = atomic_load_explicit(&ReceivedSetpoint2, std::memory_order_acquire);
	}

	double DisplayValue = static_cast<double>(CurrentValue) / 100.0;

	snprintf(Buffer, sizeof(Buffer), "Odczytana\nw. zadana\n%.2f A", DisplayValue);
	ServiceSetpointInfoPtr->copy_label(Buffer);
	ServiceSetpointInfoPtr->redraw();

	// temporary; TODO: measurement value display
	double RandomNumber = ((drand48() - 0.5) + (drand48() - 0.5) + (drand48() - 0.5)) * 50000;
	static double FiteredValue[2] = {0.0, 0.0};
	FiteredValue[SetpointNumber - 1] = 0.9999999 * FiteredValue[SetpointNumber - 1] + 0.0000001 * RandomNumber;
	snprintf(Buffer, sizeof(Buffer), "%.2f", DisplayValue + FiteredValue[SetpointNumber - 1]);
	ValueDisplayPtr->copy_label(Buffer);
	ValueDisplayPtr->redraw();
}

void acceptButtonCallback(Fl_Widget *Widget, void *Data) {
	(void)Widget;
	setpoint_adjustment_group *pThis = static_cast<setpoint_adjustment_group *>(Data);

	pThis->InputWidgetPtr->inputEnterCallback(pThis->InputWidgetPtr, nullptr);
}

void cancelButtonCallback(Fl_Widget *Widget, void *Data) {
	(void)Widget;
	setpoint_adjustment_group *pThis = static_cast<setpoint_adjustment_group *>(Data);

	pThis->InputWidgetPtr->restorePreviousValue(pThis->InputWidgetPtr, nullptr);
}

static void trimToLimits(int16_t &Value) {
	if (Value > ABSOLUTE_MAXIMUM_SETTING) {
		Value = ABSOLUTE_MAXIMUM_SETTING;
	}
	if (Value < ABSOLUTE_MINIMUM_SETTING) {
		Value = ABSOLUTE_MINIMUM_SETTING;
	}
}

/// @brief Exports a new setpoint value for the specified setpoint index, taking into account the growth value and
/// handling both multiclick and single click scenarios.
/// @param SetpointIndex The index of the setpoint to be adjusted (1 or 2)
/// @param Growth The amount by which to adjust the setpoint (positive or negative)
void exportNewSetpoint(uint8_t SetpointIndex, int16_t Growth) {
	int16_t NewValue;
	int16_t NewSetpointValue;
	if (SetpointIndex == 1) {
		NewValue = (int16_t)(atomic_load_explicit(&ReceivedSetpoint1, std::memory_order_acquire) + Growth);
		NewSetpointValue = (int16_t)(atomic_load_explicit(&ValueToBeSentSetpoint1, std::memory_order_acquire) + Growth);
		bool IsBeingAdjusted = !atomic_load_explicit(&IsFreshReceivedSetpoint1, std::memory_order_acquire);
		if (IsBeingAdjusted) {
			// multiclick case
			trimToLimits(NewSetpointValue);
			atomic_store_explicit(&ValueToBeSentSetpoint1, NewSetpointValue, std::memory_order_release);
			atomic_store_explicit(&CommandToBeSentSetpoint1, true, std::memory_order_release);
			atomic_store_explicit(&IsFreshReceivedSetpoint1, false, std::memory_order_release);
		}
		else {
			// the case of a single click or a slow click
			trimToLimits(NewValue);
			atomic_store_explicit(&ValueToBeSentSetpoint1, NewValue, std::memory_order_release);
			atomic_store_explicit(&CommandToBeSentSetpoint1, true, std::memory_order_release);
			atomic_store_explicit(&IsFreshReceivedSetpoint1, false, std::memory_order_release);
		}
	}
	else {
		NewValue = (int16_t)(atomic_load_explicit(&ReceivedSetpoint2, std::memory_order_acquire) + Growth);
		NewSetpointValue = (int16_t)(atomic_load_explicit(&ValueToBeSentSetpoint2, std::memory_order_acquire) + Growth);
		bool IsBeingAdjusted = !atomic_load_explicit(&IsFreshReceivedSetpoint2, std::memory_order_acquire);
		if (IsBeingAdjusted) {
			// multiclick case
			trimToLimits(NewSetpointValue);
			atomic_store_explicit(&ValueToBeSentSetpoint2, NewSetpointValue, std::memory_order_release);
			atomic_store_explicit(&CommandToBeSentSetpoint2, true, std::memory_order_release);
			atomic_store_explicit(&IsFreshReceivedSetpoint2, false, std::memory_order_release);
		}
		else {
			// the case of a single click or a slow click
			trimToLimits(NewValue);
			atomic_store_explicit(&ValueToBeSentSetpoint2, NewValue, std::memory_order_release);
			atomic_store_explicit(&CommandToBeSentSetpoint2, true, std::memory_order_release);
			atomic_store_explicit(&IsFreshReceivedSetpoint2, false, std::memory_order_release);
		}
	}
}

void buttonPlusOneCallback(Fl_Widget *Widget, void *Data) {
	(void)Widget;
	setpoint_adjustment_group *pThis = static_cast<setpoint_adjustment_group *>(Data);

	exportNewSetpoint(pThis->getSetpointNumber(), 100);
}

void buttonPlusTenthCallback(Fl_Widget *Widget, void *Data) {
	(void)Widget;
	setpoint_adjustment_group *pThis = static_cast<setpoint_adjustment_group *>(Data);

	exportNewSetpoint(pThis->getSetpointNumber(), 10);
}

void buttonMinusTenthCallback(Fl_Widget *Widget, void *Data) {
	(void)Widget;
	setpoint_adjustment_group *pThis = static_cast<setpoint_adjustment_group *>(Data);

	exportNewSetpoint(pThis->getSetpointNumber(), -10);
}

void buttonMinusOneCallback(Fl_Widget *Widget, void *Data) {
	(void)Widget;
	setpoint_adjustment_group *pThis = static_cast<setpoint_adjustment_group *>(Data);

	exportNewSetpoint(pThis->getSetpointNumber(), -100);
}

//.................................................................................................

power_indicator::power_indicator(int X, int Y, int W, int H, const char *Label) : Fl_Widget(X, Y, W, H, Label) {}

void power_indicator::draw() {
	const Fl_Color ColorOnActive = fl_rgb_color(0xFF, 0x5F, 0x5B);
	const Fl_Color ColorDimActive = fl_rgb_color(0xE3, 0xD3, 0x7A);
	const Fl_Color ColorOffActive = fl_rgb_color(0x00, 0x91, 0x00);
	const Fl_Color ColorRimActive = fl_rgb_color(0x5C, 0x5C, 0x5C);

	const Fl_Color ColorOnInactive = fl_rgb_color(0xE3, 0x99, 0x90);
	const Fl_Color ColorDimInactive = fl_rgb_color(0xCE, 0xC5, 0xA0);
	const Fl_Color ColorOffInactive = fl_rgb_color(0x8C, 0xB3, 0x81);
	const Fl_Color ColorRimInactive = fl_rgb_color(0xAC, 0xAC, 0xAC);

	const Fl_Color ColorUndefined = fl_rgb_color(0xD0, 0xD8, 0xD0);
	const Fl_Color ColorRimUndefined = fl_rgb_color(0xCC, 0xCC, 0xCC);

	int Diameter = (w() < h()) ? w() : h();
	int PosX = x() + (w() - Diameter) / 2;
	int PosY = y() + (h() - Diameter) / 2;

	if (State == indicator_light_state::UNDEFINED) {
		fl_color(ColorRimUndefined);
	}
	else {
		fl_color(Active ? ColorRimActive : ColorRimInactive);
	}
	fl_pie(PosX, PosY, Diameter, Diameter, 0.0, 360.0);

	int Rim = (Diameter >= 12) ? 4 : 1;
	int Inner = Diameter - 2 * Rim;
	if (Inner > 0) {
		if (indicator_light_state::ON == State) {
			fl_color(Active ? ColorOnActive : ColorOnInactive);
		}
		else if (indicator_light_state::DIM == State) {
			fl_color(Active ? ColorDimActive : ColorDimInactive);
		}
		else if (indicator_light_state::UNDEFINED == State) {
			fl_color(ColorUndefined);
		}
		else {
			fl_color(Active ? ColorOffActive : ColorOffInactive);
		}

		fl_pie(PosX + Rim, PosY + Rim, Inner, Inner, 0.0, 360.0);
	}
}

void power_indicator::setState(indicator_light_state NewState) {
	State = NewState;
	redraw();
}

void power_indicator::activate() {
	Active = true;
	redraw();
}

void power_indicator::deactivate() {
	Active = false;
	redraw();
}

//.............................................................................................
status_bar_group_on_error::status_bar_group_on_error(int X, int Y, int W, int H) : Fl_Group(X, Y, W, H) {
	FramePtr = new Fl_Box(X, Y, W, H);
	FramePtr->box(FL_FLAT_BOX);
	FramePtr->color(FL_RED);

	int FrameThickness = 5;
	CommunicationErrorMessagePtr =
	    new Fl_Box(X + FrameThickness, Y + FrameThickness, W - 2 * FrameThickness, H - 2 * FrameThickness);
	CommunicationErrorMessagePtr->box(FL_FLAT_BOX);
	CommunicationErrorMessagePtr->color(FL_YELLOW);
	CommunicationErrorMessagePtr->labelcolor(FL_BLACK);
	CommunicationErrorMessagePtr->align(FL_ALIGN_CENTER | FL_ALIGN_INSIDE);
	CommunicationErrorMessagePtr->labelsize(16);
	CommunicationErrorMessagePtr->labelfont(FL_HELVETICA_BOLD);

	CommunicationErrorMessagePtr->label("Brak transmisji");
	end();
}

status_bar_group_normal::status_bar_group_normal(int X, int Y, int W, int H) : Fl_Group(X, Y, W, H) {
	SeparatorPtr = new Fl_Box(X, Y, W, 1);
	SeparatorPtr->box(FL_FLAT_BOX);
	SeparatorPtr->color(SEPARATOR_COLOR);

	int Space = 5;
	NormalMessagePtr = new Fl_Box(X + Space, Y + Space, W - 2 * Space, H - 2 * Space);
	NormalMessagePtr->box(FL_FLAT_BOX);
	NormalMessagePtr->color(COLOR_BACKGROUND);
	NormalMessagePtr->labelcolor(FL_BLACK);
	NormalMessagePtr->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
	NormalMessagePtr->labelsize(12);
	NormalMessagePtr->labelfont(FL_HELVETICA);

	NormalMessagePtr->label("Status: OK");
	end();
}

//.............................................................................................

void initializeFailureMessageWidget() {
	FailureMessagePtr = new Fl_Box(0, MAIN_MENU_HEIGHT, MAIN_WINDOW_WIDTH, MAIN_WINDOW_HEIGHT - MAIN_MENU_HEIGHT, "");
	FailureMessagePtr->box(FL_FLAT_BOX);
	FailureMessagePtr->color(FL_YELLOW);
	FailureMessagePtr->labelsize(20);
	FailureMessagePtr->labelfont(FL_HELVETICA_BOLD);
}

void initializeGraphicWidgets() {
	initializeFailureMessageWidget();
	FailureMessagePtr->hide();

	// the percentage ratio of the height of the first window to that of the second
	int FirstToSecondHeightPercentageRatio = 80; // %
	int UsableHeight = MAIN_WINDOW_HEIGHT - MAIN_MENU_HEIGHT - STATUS_BAR_HEIGHT;
	int SecondHeight = (100 * UsableHeight) / (FirstToSecondHeightPercentageRatio + 200);
	int FirstHeight = UsableHeight - SecondHeight - SecondHeight;
#if 0 // show heights of sections in the GUI layout
	std::cout << "Heights: " << FirstHeight << ", " << SecondHeight << ", " << SecondHeight << '\n';
#endif
	PowerContactorGroupPtr = new power_contactor_group(0, MAIN_MENU_HEIGHT, MAIN_WINDOW_WIDTH, FirstHeight);

	SetpointGroup1Ptr =
	    new setpoint_adjustment_group(0, MAIN_MENU_HEIGHT + FirstHeight, MAIN_WINDOW_WIDTH, SecondHeight, 1);
	SetpointGroup1Ptr->setTitle("Prąd w kwadrupolu górnym");

	SetpointGroup2Ptr = new setpoint_adjustment_group(0, MAIN_MENU_HEIGHT + FirstHeight + SecondHeight,
	                                                  MAIN_WINDOW_WIDTH, SecondHeight, 2);
	SetpointGroup2Ptr->setTitle("Prąd w kwadrupolu dolnym");

	StatusBarCommunicationErrorPtr = new status_bar_group_on_error(0, MAIN_MENU_HEIGHT + FirstHeight + 2 * SecondHeight,
	                                                               MAIN_WINDOW_WIDTH, STATUS_BAR_HEIGHT);
	StatusBarCommunicationErrorPtr->hide();

	StatusBarNormalPtr = new status_bar_group_normal(0, MAIN_MENU_HEIGHT + FirstHeight + 2 * SecondHeight,
	                                                 MAIN_WINDOW_WIDTH, STATUS_BAR_HEIGHT);
	StatusBarNormalPtr->show();
}

void showFailureMessageWidget(initialization_failure_codes FailureCodeForGui) {
	std::string ErrorMessage = "Błąd krytyczny\npodczas startu aplikacji\n\n(";
	if (static_cast<size_t>(FailureCodeForGui) < INITIALIZATION_FAILURE_TEXTS_COUNT) {
		ErrorMessage += InitializationFailureTextsPtr[static_cast<uint8_t>(FailureCodeForGui)];
		ErrorMessage += ")\n\nZamknij aplikację\n";
	}
	else {
		ErrorMessage += "Nieznany błąd inicjalizacji";
	}
	FailureMessagePtr->copy_label(ErrorMessage.c_str());
	FailureMessagePtr->show();
	if (atomic_load_explicit(&VerboseMode, std::memory_order_acquire)) {
		std::cout << "--------------------------------------GUI FAILURE MESSAGE--------------------------------------"
		          << '\n';
		std::cout << ErrorMessage << '\n';
		std::cout << "-----------------------------------------------------------------------------------------------"
		          << '\n';
	}
}

//=================================================================================================
// Definitions of functions related to peripheral thread
//=================================================================================================

void refreshGuiNormal() {
	if (0 == PowerContactorGroupPtr->active()) {
		PowerContactorGroupPtr->activate();
	}
	if (0 == SetpointGroup1Ptr->active()) {
		SetpointGroup1Ptr->activate();
	}
	if (0 == SetpointGroup2Ptr->active()) {
		SetpointGroup2Ptr->activate();
	}

	if (0 != StatusBarCommunicationErrorPtr->visible()) {
		StatusBarCommunicationErrorPtr->hide();
	}
	if (0 == StatusBarNormalPtr->visible()) {
		StatusBarNormalPtr->show();
	}

	indicator_light_state IndicatorCurrentState;
	switch (atomic_load_explicit(&ReceivedMainPowerState, std::memory_order_acquire)) {
	case main_power_state::UNDEFINED:
		IndicatorCurrentState = indicator_light_state::UNDEFINED;
		PowerContactorGroupPtr->setButtonActivity(true);
		PowerContactorGroupPtr->setButtonLabel("?");
		PowerContactorGroupPtr->setStateDescriptionText("Stycznik nieokreślony");
		SetpointGroup1Ptr->deactivateButtons();
		SetpointGroup2Ptr->deactivateButtons();
		break;
	case main_power_state::ON:
		IndicatorCurrentState = indicator_light_state::ON;
		PowerContactorGroupPtr->setButtonActivity(true);
		PowerContactorGroupPtr->setButtonLabel("Wyłącz");
		PowerContactorGroupPtr->setStateDescriptionText("Stycznik włączony");
		SetpointGroup1Ptr->activateButtons();
		SetpointGroup2Ptr->activateButtons();
		break;
	case main_power_state::OFF:
		IndicatorCurrentState = indicator_light_state::OFF;
		PowerContactorGroupPtr->setButtonActivity(true);
		PowerContactorGroupPtr->setButtonLabel("Włącz");
		PowerContactorGroupPtr->setStateDescriptionText("Stycznik wyłączony");
		SetpointGroup1Ptr->deactivateButtons();
		SetpointGroup2Ptr->deactivateButtons();
		break;
	case main_power_state::RISING:
	case main_power_state::FALLING:
		IndicatorCurrentState = indicator_light_state::DIM;
		PowerContactorGroupPtr->setButtonActivity(false);
		PowerContactorGroupPtr->setStateDescriptionText("W trakcie przełączania");
		SetpointGroup1Ptr->deactivateButtons();
		SetpointGroup2Ptr->deactivateButtons();
		break;
	default:
		std::cout << "Unexpected main power state" << '\n';
		PowerContactorGroupPtr->setButtonActivity(true);
		PowerContactorGroupPtr->setStateDescriptionText("Nieznany stan stycznika");
		SetpointGroup1Ptr->deactivateButtons();
		SetpointGroup2Ptr->deactivateButtons();
		break;
	}
	PowerContactorGroupPtr->setIndicatorState(IndicatorCurrentState);

	// Update setpoint displays
	SetpointGroup1Ptr->updateReceivedSetpoint();
	SetpointGroup2Ptr->updateReceivedSetpoint();

	PowerContactorGroupPtr->redraw();
	SetpointGroup1Ptr->redraw();
	SetpointGroup2Ptr->redraw();
	StatusBarNormalPtr->redraw();

	if (0 < StatusLevelForGui.load(std::memory_order_acquire)) {
		SetpointGroup1Ptr->ServiceSetpointInfoPtr->show();
		SetpointGroup2Ptr->ServiceSetpointInfoPtr->show();
	}
	else {
		SetpointGroup1Ptr->ServiceSetpointInfoPtr->hide();
		SetpointGroup2Ptr->ServiceSetpointInfoPtr->hide();
	}

	bool IsSetpoint1Focused = SetpointGroup1Ptr->areFocusedInputWidgets();
	bool IsSetpoint2Focused = SetpointGroup2Ptr->areFocusedInputWidgets();

	if (IsSetpoint1Focused) {
		SetpointGroup1Ptr->AcceptButtonPtr->show();
		SetpointGroup1Ptr->CancelButtonPtr->show();
	}
	else {
		SetpointGroup1Ptr->AcceptButtonPtr->hide();
		SetpointGroup1Ptr->CancelButtonPtr->hide();
		if (SetpointGroup1Ptr->isSetpointBeingEdited()) {
			SetpointGroup1Ptr->InputWidgetPtr->restorePreviousValue(SetpointGroup1Ptr->InputWidgetPtr, nullptr);
		}
	}
	if (IsSetpoint2Focused) {
		SetpointGroup2Ptr->AcceptButtonPtr->show();
		SetpointGroup2Ptr->CancelButtonPtr->show();
	}
	else {
		SetpointGroup2Ptr->AcceptButtonPtr->hide();
		SetpointGroup2Ptr->CancelButtonPtr->hide();
		if (SetpointGroup2Ptr->isSetpointBeingEdited()) {
			SetpointGroup2Ptr->InputWidgetPtr->restorePreviousValue(SetpointGroup2Ptr->InputWidgetPtr, nullptr);
		}
	}

#if 1 // Debug setpoint focus changes
	static bool PreviousSetpoint1Focus = false;
	static bool PreviousSetpoint2Focus = false;
	if ((PreviousSetpoint1Focus != IsSetpoint1Focused) || (PreviousSetpoint2Focus != IsSetpoint2Focused)) {
		std::cout << "Setpoint focus changed: ";
		std::cout << (int)(PreviousSetpoint1Focus ? 1 : (PreviousSetpoint2Focus ? 2 : 0)) << " -> ";
		std::cout << (int)(IsSetpoint1Focused ? 1 : (IsSetpoint2Focused ? 2 : 0)) << '\n';
	}
	PreviousSetpoint1Focus = IsSetpoint1Focused;
	PreviousSetpoint2Focus = IsSetpoint2Focused;
#endif // Debug setpoint focus changes

#if 1 // Debug setpoint edit state changes
	static bool PreviousSetpoint1EditState = false;
	static bool PreviousSetpoint2EditState = false;
	if ((PreviousSetpoint1EditState != SetpointGroup1Ptr->isSetpointBeingEdited()) || 
		(PreviousSetpoint2EditState != SetpointGroup2Ptr->isSetpointBeingEdited())) {
		std::cout << "Setpoints being edited: " << (SetpointGroup1Ptr->isSetpointBeingEdited()? '+' : '-') << ' ';
		std::cout << (SetpointGroup2Ptr->isSetpointBeingEdited()? '+' : '-') << '\n';
	}
	PreviousSetpoint1EditState = SetpointGroup1Ptr->isSetpointBeingEdited();
	PreviousSetpoint2EditState = SetpointGroup2Ptr->isSetpointBeingEdited();
#endif

}

void refreshGuiOnCriticalError() {
	if (0 != PowerContactorGroupPtr->visible()) {
		PowerContactorGroupPtr->hide();
	}
	if (0 != SetpointGroup1Ptr->visible()) {
		SetpointGroup1Ptr->hide();
	}
	if (0 != SetpointGroup2Ptr->visible()) {
		SetpointGroup2Ptr->hide();
	}
	if (0 != StatusBarCommunicationErrorPtr->visible()) {
		StatusBarCommunicationErrorPtr->hide();
	}
	if (0 != StatusBarNormalPtr->visible()) {
		StatusBarNormalPtr->hide();
	}
	if (0 == FailureMessagePtr->visible()) {
		FailureMessagePtr->show();
	}

	usart_low_level_error CurrentUsartError = atomic_load_explicit(&ReceivedUsartErrorCode, std::memory_order_acquire);

	std::string ErrorMessage = "Błąd krytyczny\n\n(USART: ";
	if (static_cast<size_t>(CurrentUsartError) < USART_FAILURE_TEXTS_COUNT) {
		ErrorMessage += UsartFailureTextsPtr[static_cast<size_t>(CurrentUsartError)];
		ErrorMessage += ")\n\nZamknij aplikację\n";
	}
	else {
		ErrorMessage += "Nieznany błąd)";
	}
	FailureMessagePtr->copy_label(ErrorMessage.c_str());
	FailureMessagePtr->redraw();
}

void refreshGuiOnCommunicationError() {
	if (0 != PowerContactorGroupPtr->active()) {
		PowerContactorGroupPtr->deactivate();
	}
	if (0 != SetpointGroup1Ptr->active()) {
		SetpointGroup1Ptr->deactivate();
	}
	if (0 != SetpointGroup2Ptr->active()) {
		SetpointGroup2Ptr->deactivate();
	}

	if (0 == StatusBarCommunicationErrorPtr->visible()) {
		StatusBarCommunicationErrorPtr->show();
	}
	if (0 != StatusBarNormalPtr->visible()) {
		StatusBarNormalPtr->hide();
	}
}

void refreshGui(void *Data) {
	(void)Data; // intentionally unused

	assert(FailureMessagePtr != nullptr);
	assert(PowerContactorGroupPtr != nullptr);
	assert(SetpointGroup2Ptr != nullptr);
	assert(SetpointGroup1Ptr != nullptr);
	assert(ServiceInformationPtr != nullptr);

	uint8_t CommunicationQualityPercentage =
	    atomic_load_explicit(&ReceivedCommunicationQuality, std::memory_order_acquire);
	uint8_t CommunicationQualityTotalPercentage =
	    atomic_load_explicit(&ReceivedTotalCommunicationQuality, std::memory_order_acquire);

	// refresh ServiceInformationPtr
	if (0 < StatusLevelForGui.load(std::memory_order_acquire)) {
		static char LocalVersionString[sizeof(ReceivedVersionString)];
		static char LocalStatusString[sizeof(ReceivedStatusString)];
		static bool LocalBuffersInitialized = false;
		if (!LocalBuffersInitialized) {
			memset(LocalVersionString, 0, sizeof(LocalVersionString));
			memset(LocalStatusString, 0, sizeof(LocalStatusString));
			LocalBuffersInitialized = true;
		}
		if (IsFreshReceivedVersionString.load(std::memory_order_acquire)) {
			strncpy(LocalVersionString, ReceivedVersionString, sizeof(LocalVersionString));
			LocalVersionString[sizeof(LocalVersionString) - 1] = '\0';
			IsFreshReceivedVersionString.store(false, std::memory_order_release);
#if 0 // show LocalVersionString for debugging purposes
			std::cout << "LocalVersionString: [" << LocalVersionString << "]\n";
#endif
		}
		if (IsFreshReceivedStatusString.load(std::memory_order_acquire)) {
			strncpy(LocalStatusString, ReceivedStatusString, sizeof(LocalStatusString));
			LocalStatusString[sizeof(LocalStatusString) - 1] = '\0';
			IsFreshReceivedStatusString.store(false, std::memory_order_release);

#if 0 // show LocalStatusString for debugging purposes
			std::cout << "LocalStatusString: [" << LocalStatusString << "]\n";
#endif
		}

		std::string VersionString_temp(LocalVersionString, strlen(LocalVersionString));

		static std::string ServiceInformationString;
		ServiceInformationString = "Transmisja\n";
		ServiceInformationString += "bieżąca: " + std::to_string(CommunicationQualityPercentage) + "%\n";
		ServiceInformationString += "ogółem: " + std::to_string(CommunicationQualityTotalPercentage) + "%\n";
		ServiceInformationString += "Wersja aplikacji:\n";
		ServiceInformationString += CompilationTime + '\n';
		ServiceInformationString += "Wersja sterownika:\n";
		ServiceInformationString += VersionString_temp + '\n';

		static std::string StatusStringInMemory;
		if (strlen(LocalStatusString) > 30) {
			// split the status string
			// (for example: "sig2 LH LH LH LH i2c 0 0 uart 2 fsm 0" -> "Status: LH LH LH LH", "i2c 0 0 uart 2 fsm 0")
			//                          111111111122222222223333333
			//                0123456789012345678901234567890123456
			LocalStatusString[16] = '\0';
			std::string StatusString_temp1(LocalStatusString + 5, strlen(LocalStatusString + 5));
			std::string StatusString_temp2(LocalStatusString + 17, strlen(LocalStatusString + 17));

			StatusStringInMemory = "ST: " + StatusString_temp1 + '\n';
			StatusStringInMemory += StatusString_temp2;
		}
		ServiceInformationString += StatusStringInMemory;

#if 0  // show ServiceInformationString for debugging purposes
		static char OldLocalVersionString[sizeof(ReceivedVersionString)];
		if (strcmp(OldLocalVersionString, LocalVersionString) != 0) {
			strncpy(OldLocalVersionString, LocalVersionString, sizeof(OldLocalVersionString));
			OldLocalVersionString[sizeof(OldLocalVersionString) - 1] = '\0';
			std::cout << "\nLocalVersionString changed: [" << LocalVersionString << "]\n\n";

			std::cout << "ServiceInformationString: [" << ServiceInformationString << "]\n\n";
		}
#endif // show ServiceInformationString for debugging purposes

		ServiceInformationPtr->label(ServiceInformationString.c_str());
		ServiceInformationPtr->show();
	}
	else {
		ServiceInformationPtr->hide();
	}
	ServiceInformationPtr->redraw();

	// Critical errors check
	if (atomic_load_explicit(&ReceivedUsartErrorCode, std::memory_order_acquire) != usart_low_level_error::NO_ERROR) {
		refreshGuiOnCriticalError();
		return;
	}

	// Reset the failure message visibility if no critical errors are present

	if (0 != FailureMessagePtr->visible()) {
		FailureMessagePtr->hide();
	}
	if (0 == PowerContactorGroupPtr->visible()) {
		PowerContactorGroupPtr->show();
	}
	if (0 == SetpointGroup1Ptr->visible()) {
		SetpointGroup1Ptr->show();
	}
	if (0 == SetpointGroup2Ptr->visible()) {
		SetpointGroup2Ptr->show();
	}

	// Communication error check
	if (CommunicationQualityPercentage < COMMUNICATION_QUALITY_THRESHOLD) {
		refreshGuiOnCommunicationError();
		return;
	}
	refreshGuiNormal();
}
