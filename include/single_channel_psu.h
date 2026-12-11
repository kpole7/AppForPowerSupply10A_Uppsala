/// @file single_channel_psu.h
/// @brief Declaration of setpoint widgets for the power supply GUI.

#ifndef SINGLE_CHANNEL_PSU_H
#define SINGLE_CHANNEL_PSU_H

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

	static bool isValidNumber(const char *Text, double &OutValue);
	static void inputChangeCallback(Fl_Widget *Widget, void *Data);

  public:
	setpoint_input_widget(int X, int Y, int W, int H, uint8_t SetpointNum);
	int handle(int Event) override;
	[[nodiscard]] bool isFocused() const { return IsFocused; }
	static void restorePreviousValue(Fl_Widget *Widget, void *Data);
	static void inputEnterCallback(Fl_Widget *Widget, void *Data);
	static void inputEscapeCallback(Fl_Widget *Widget, void *Data);
	[[nodiscard]] bool isBeingEdited() const;
	[[nodiscard]] int16_t getLastValidValue() const { return LastValidValue; }
	void setNewValue(int16_t Value);
	void clearFocused() { IsFocused = false; }

	friend class single_channel_group;
};

class focus_tracking_button : public Fl_Button {
  private:
	bool IsFocused{false};

  public:
	focus_tracking_button(int X, int Y, int W, int H, const char *Label = nullptr) : Fl_Button(X, Y, W, H, Label) {}
	int handle(int Event) override;
	[[nodiscard]] bool isFocused() const { return IsFocused; }
};

/// Setpoint adjustment widget group: displays setpoint value and provides adjustment buttons
class single_channel_group : public Fl_Group {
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

	void updateMeasurementDisplay();
	void updateReceivedSetpoint();

  public:
	single_channel_group(int X, int Y, int W, int H, uint8_t SetpointNumber);
	void setTitle(const char *Title);

	[[nodiscard]] uint8_t getSetpointNumber() const { return SetpointNumber; }
	void activateButtons();
	void deactivateButtons();
	[[nodiscard]] bool areFocusedInputWidgets() const;
	[[nodiscard]] bool isSetpointBeingEdited() const { return InputWidgetPtr->isBeingEdited(); }
	[[nodiscard]] int16_t getValidSetpoint() const { return InputWidgetPtr->getLastValidValue(); }
	void setValidSetpoint(int16_t Value) { InputWidgetPtr->setNewValue(Value); }
	void clearFocusFlag() { InputWidgetPtr->clearFocused(); }

	friend void refreshGuiSingleChannel();

	friend void acceptButtonCallback(Fl_Widget *Widget, void *Data);
	friend void cancelButtonCallback(Fl_Widget *Widget, void *Data);
};

//=================================================================================================
// Global variables
//=================================================================================================

extern single_channel_group *SetpointGroup1Ptr;
extern single_channel_group *SetpointGroup2Ptr;

//=================================================================================================
// Global functions
//=================================================================================================

extern void refreshGuiSingleChannel();

#endif // SINGLE_CHANNEL_PSU_H