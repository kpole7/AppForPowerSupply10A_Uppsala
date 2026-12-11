/// @file single_channel_psu.cpp
/// @brief Implementation of setpoint widgets for the power supply GUI.

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <memory>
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

#include "multithread_resources.h"
#include "single_channel_psu.h"

//=================================================================================================
// Preprocessor directives
//=================================================================================================

#define VALID_INPUT_COLOR FL_WHITE
#define INVALID_INPUT_COLOR FL_YELLOW

//=================================================================================================
// Global variables
//=================================================================================================

single_channel_group *SetpointGroup1Ptr;
single_channel_group *SetpointGroup2Ptr;

//=================================================================================================
// Function definitions
//=================================================================================================

//=================================================================================================
// Local function prototypes
//=================================================================================================

static void trimToLimits(int16_t &Value);
static void exportNewSetpoint(uint8_t SetpointIndex, int16_t Growth);
void acceptButtonCallback(Fl_Widget *Widget, void *Data);
void cancelButtonCallback(Fl_Widget *Widget, void *Data);
static void buttonPlusOneCallback(Fl_Widget *Widget, void *Data);
static void buttonPlusTenthCallback(Fl_Widget *Widget, void *Data);
static void buttonMinusTenthCallback(Fl_Widget *Widget, void *Data);
static void buttonMinusOneCallback(Fl_Widget *Widget, void *Data);

//.................................................................................................
// The implementation of the setpoint_input_widget class
//.................................................................................................

//.................................................................................................
// single_channel_group implementation
//.................................................................................................

single_channel_group::single_channel_group(int X, int Y, int W, int H, uint8_t SetpointNumber)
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

	CancelButtonPtr =
	    new focus_tracking_button(X + 90 + ValueDisplayWidth + AmpereLabelWidth + 5 + 30, Y + 54, 25, 25, "✖");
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

	ServiceSetpointInfoPtr = new Fl_Box(X + 220, Y + 100, 75, 34, "");
	ServiceSetpointInfoPtr->box(FL_NO_BOX);
#if 0 // show setpoint border
	ServiceSetpointInfoPtr->box(FL_FLAT_BOX);
#endif
	ServiceSetpointInfoPtr->labelfont(FL_COURIER);
	ServiceSetpointInfoPtr->labelsize(12);
	ServiceSetpointInfoPtr->labelcolor(FL_BLACK);
	ServiceSetpointInfoPtr->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
	ServiceSetpointInfoPtr->hide();

	end();
}

void single_channel_group::activateButtons() {
	Button_Plus1Ptr->activate();
	Button_Plus01Ptr->activate();
	Button_Minus01Ptr->activate();
	Button_Minus1Ptr->activate();
	InputWidgetPtr->activate();
}

void single_channel_group::deactivateButtons() {
	Button_Plus1Ptr->deactivate();
	Button_Plus01Ptr->deactivate();
	Button_Minus01Ptr->deactivate();
	Button_Minus1Ptr->deactivate();
	InputWidgetPtr->deactivate();
	InputWidgetPtr->clearFocused();
}

bool single_channel_group::areFocusedInputWidgets() const {
	return InputWidgetPtr->isFocused() || AcceptButtonPtr->isFocused() || CancelButtonPtr->isFocused();
}

void single_channel_group::setTitle(const char *Title) {
	TitlePtr->label(Title);
	TitlePtr->redraw();
}
void single_channel_group::updateMeasurementDisplay() {
	char Buffer[100];

	int16_t CurrentValue;
	if (SetpointNumber == 1) {
		CurrentValue = atomic_load_explicit(&MeasuredSample1, std::memory_order_acquire);
	}
	else {
		CurrentValue = atomic_load_explicit(&MeasuredSample2, std::memory_order_acquire);
	}

	double DisplayValue = static_cast<double>(CurrentValue) / 100.0;

	snprintf(Buffer, sizeof(Buffer), "%.2f", DisplayValue);
	ValueDisplayPtr->copy_label(Buffer);
}

void single_channel_group::updateReceivedSetpoint() {
	char Buffer[100];

	int16_t CurrentValue;
	if (SetpointNumber == 1) {
		CurrentValue = atomic_load_explicit(&ReceivedSetpoint1, std::memory_order_acquire);
	}
	else {
		CurrentValue = atomic_load_explicit(&ReceivedSetpoint2, std::memory_order_acquire);
	}

	double DisplayValue = static_cast<double>(CurrentValue) / 100.0;

	snprintf(Buffer, sizeof(Buffer), "Odczytana\nw. zadana\n%6.2f A", DisplayValue);
	ServiceSetpointInfoPtr->copy_label(Buffer);
	ServiceSetpointInfoPtr->redraw();

	snprintf(Buffer, sizeof(Buffer), "%.2f", DisplayValue);
	ValueDisplayPtr->copy_label(Buffer);
}

void acceptButtonCallback(Fl_Widget *Widget, void *Data) {
	(void)Widget;
	single_channel_group *pThis = static_cast<single_channel_group *>(Data);

	setpoint_input_widget::inputEnterCallback(pThis->InputWidgetPtr, nullptr);
}

void cancelButtonCallback(Fl_Widget *Widget, void *Data) {
	(void)Widget;
	single_channel_group *pThis = static_cast<single_channel_group *>(Data);

	setpoint_input_widget::restorePreviousValue(pThis->InputWidgetPtr, nullptr);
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
	if (SetpointIndex == 1) {
		NewValue = (int16_t)(SetpointGroup1Ptr->getValidSetpoint() + Growth);
		trimToLimits(NewValue);
		SetpointGroup1Ptr->setValidSetpoint(NewValue);
		atomic_store_explicit(&ValueToBeSentSetpoint1, NewValue, std::memory_order_release);
		atomic_store_explicit(&CommandToBeSentSetpoint1, true, std::memory_order_release);
	}
	else {
		NewValue = (int16_t)(SetpointGroup2Ptr->getValidSetpoint() + Growth);
		trimToLimits(NewValue);
		SetpointGroup2Ptr->setValidSetpoint(NewValue);
		atomic_store_explicit(&ValueToBeSentSetpoint2, NewValue, std::memory_order_release);
		atomic_store_explicit(&CommandToBeSentSetpoint2, true, std::memory_order_release);
	}
}

void buttonPlusOneCallback(Fl_Widget *Widget, void *Data) {
	(void)Widget;
	single_channel_group *pThis = static_cast<single_channel_group *>(Data);

	exportNewSetpoint(pThis->getSetpointNumber(), 100);
}

void buttonPlusTenthCallback(Fl_Widget *Widget, void *Data) {
	(void)Widget;
	single_channel_group *pThis = static_cast<single_channel_group *>(Data);

	exportNewSetpoint(pThis->getSetpointNumber(), 10);
}

void buttonMinusTenthCallback(Fl_Widget *Widget, void *Data) {
	(void)Widget;
	single_channel_group *pThis = static_cast<single_channel_group *>(Data);

	exportNewSetpoint(pThis->getSetpointNumber(), -10);
}

void buttonMinusOneCallback(Fl_Widget *Widget, void *Data) {
	(void)Widget;
	single_channel_group *pThis = static_cast<single_channel_group *>(Data);

	exportNewSetpoint(pThis->getSetpointNumber(), -100);
}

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
		}
		else {
			trimToLimits(NewSetpoint);
			atomic_store_explicit(&ValueToBeSentSetpoint2, NewSetpoint, std::memory_order_release);
			atomic_store_explicit(&CommandToBeSentSetpoint2, true, std::memory_order_release);
		}
	}
	pThis->value(pThis->LastValidText.c_str());
	pThis->color(VALID_INPUT_COLOR);
	pThis->redraw();
}

void setpoint_input_widget::inputEscapeCallback(Fl_Widget *Widget, void *Data) {
	setpoint_input_widget *pThis = static_cast<setpoint_input_widget *>(Widget);
	(void)Data;

	restorePreviousValue(pThis, nullptr);
}

bool setpoint_input_widget::isBeingEdited() const { return value() != LastValidText; }

void setpoint_input_widget::setNewValue(int16_t Value) {
	assert(Value >= ABSOLUTE_MINIMUM_SETTING);
	assert(Value <= ABSOLUTE_MAXIMUM_SETTING);
	LastValidValue = Value;

	char Buffer[100];
	snprintf(Buffer, sizeof(Buffer), "%.2f", static_cast<double>(Value) / 100.0);
	LastValidText = Buffer;

	value(LastValidText.c_str());
}

setpoint_input_widget::setpoint_input_widget(int X, int Y, int W, int H, uint8_t SetpointNum)
    : Fl_Input(X, Y, W, H), SetpointNumber(SetpointNum), LastValidText("0.00") {
	box(FL_DOWN_BOX);
	textfont(FL_COURIER);
	textsize(22);
	textcolor(FL_BLACK);

	when(FL_WHEN_CHANGED | FL_WHEN_ENTER_KEY);
	callback(inputChangeCallback);

	value(LastValidText.c_str());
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
		if (0 != active()) {
			IsFocused = true;
		}
		return 1;
	}

	return Fl_Input::handle(Event);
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

void refreshGuiSingleChannel() {
	bool IsSetpoint1Focused = SetpointGroup1Ptr->areFocusedInputWidgets();
	if (IsSetpoint1Focused) {
		bool IsSetpoint1BeingEdited = SetpointGroup1Ptr->isSetpointBeingEdited();
		if (IsSetpoint1BeingEdited) {
			SetpointGroup1Ptr->AcceptButtonPtr->show();
			SetpointGroup1Ptr->CancelButtonPtr->show();
		}
		else {
			SetpointGroup1Ptr->AcceptButtonPtr->hide();
			SetpointGroup1Ptr->CancelButtonPtr->hide();
		}
	}
	else {
		SetpointGroup1Ptr->AcceptButtonPtr->hide();
		SetpointGroup1Ptr->CancelButtonPtr->hide();
		if (SetpointGroup1Ptr->isSetpointBeingEdited()) {
			setpoint_input_widget::restorePreviousValue(SetpointGroup1Ptr->InputWidgetPtr, nullptr);
		}
	}
	bool IsSetpoint2Focused = SetpointGroup2Ptr->areFocusedInputWidgets();
	if (IsSetpoint2Focused) {
		bool IsSetpoint2BeingEdited = SetpointGroup2Ptr->isSetpointBeingEdited();
		if (IsSetpoint2BeingEdited) {
			SetpointGroup2Ptr->AcceptButtonPtr->show();
			SetpointGroup2Ptr->CancelButtonPtr->show();
		}
		else {
			SetpointGroup2Ptr->AcceptButtonPtr->hide();
			SetpointGroup2Ptr->CancelButtonPtr->hide();
		}
	}
	else {
		SetpointGroup2Ptr->AcceptButtonPtr->hide();
		SetpointGroup2Ptr->CancelButtonPtr->hide();
		if (SetpointGroup2Ptr->isSetpointBeingEdited()) {
			setpoint_input_widget::restorePreviousValue(SetpointGroup2Ptr->InputWidgetPtr, nullptr);
		}
	}

	SetpointGroup1Ptr->updateMeasurementDisplay();
	SetpointGroup2Ptr->updateMeasurementDisplay();

	if (0 < StatusLevelForGui.load(std::memory_order_acquire)) {
		SetpointGroup1Ptr->updateReceivedSetpoint();
		SetpointGroup2Ptr->updateReceivedSetpoint();

		SetpointGroup1Ptr->ServiceSetpointInfoPtr->show();
		SetpointGroup2Ptr->ServiceSetpointInfoPtr->show();
	}
	else {
		SetpointGroup1Ptr->ServiceSetpointInfoPtr->hide();
		SetpointGroup2Ptr->ServiceSetpointInfoPtr->hide();
	}

	SetpointGroup1Ptr->redraw();
	SetpointGroup2Ptr->redraw();

#if 0  // Debug setpoint focus changes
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

#if 0 // Debug setpoint edit state changes
	static bool PreviousSetpoint1EditState = false;
	static bool PreviousSetpoint2EditState = false;
	if ((PreviousSetpoint1EditState != SetpointGroup1Ptr->isSetpointBeingEdited()) ||
	    (PreviousSetpoint2EditState != SetpointGroup2Ptr->isSetpointBeingEdited())) {
		std::cout << "Setpoints being edited: " << (SetpointGroup1Ptr->isSetpointBeingEdited() ? '+' : '-') << ' ';
		std::cout << (SetpointGroup2Ptr->isSetpointBeingEdited() ? '+' : '-') << '\n';
	}
	PreviousSetpoint1EditState = SetpointGroup1Ptr->isSetpointBeingEdited();
	PreviousSetpoint2EditState = SetpointGroup2Ptr->isSetpointBeingEdited();
#endif
}