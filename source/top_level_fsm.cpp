/// @file top_level_fsm.cpp
/// @brief Implementation of the top-level finite state machine (FSM) for the application.
/// @details This file contains the logic for managing the sequencies of commands that control
/// the external device

#include "top_level_fsm.h"
#include "communication_quality.h"
#include "config.h"
#include "debug_tools.h"
#include "modified_rstl_master.h"
#include "multithread_resources.h"
#include "peripheral_thread.h"

#include <cassert>
#include <cmath>
#include <cstdint>
#include <iostream>

//=================================================================================================
// Preprocessor directives
//=================================================================================================

#define OPTIONAL_INITIAL_PAUSE_TICKS 50 // in ticks TODO

#define OPTIONAL_IDLE_PAUSE_TICKS 50 // in ticks TODO

#define REST_BREAK_TICKS 20 // in ticks TODO

//=================================================================================================
// Types and classes
//=================================================================================================

enum class top_level_fsm_states : uint8_t {
	// Initialization states
	UNINITIALIZED = 0,
	GETTING_VERSION = 1,
	OPTIONAL_INITIAL_PAUSE = 2, // used after transmission failures during initialization

	// Monitoring-only states
	OPTIONAL_IDLE_PAUSE = 3, // used after transmission failures during normal operation
	CHECKING_STATUS = 4,
	SELECTING_CHANNEL_1 = 5,
	CHECKING_CHANNEL_1 = 6,
	GETTING_SETPOINT_1 = 7,
	SELECTING_CHANNEL_2 = 8,
	CHECKING_CHANNEL_2 = 9,
	GETTING_SETPOINT_2 = 10,
	REST_BREAK = 11, // can be finished if a new order arrives

	// User interaction states in response to a 'power on' request
	POWER_ON_EXECUTING = 12,
	POWER_ON_CHECKING = 13, // i.e. checking status
	POWER_ON_SUMMARY = 14,

	// User interaction states in response to a 'power off' request
	POWER_OFF_EXECUTING = 15,
	POWER_OFF_CHECKING = 16, // i.e. checking status
	POWER_OFF_SUMMARY = 17,

	// User interaction states in response to a 'change setpoint 1' request
	SETPOINT_1_SELECTING_CHANNEL = 18,
	SETPOINT_1_CHECKING_CHANNEL = 19,
	SETPOINT_1_EXECUTING = 20,
	SETPOINT_1_SUMMARY = 21,

	// User interaction states in response to a 'change setpoint 2' request
	SETPOINT_2_SELECTING_CHANNEL = 22,
	SETPOINT_2_CHECKING_CHANNEL = 23,
	SETPOINT_2_EXECUTING = 24,
	SETPOINT_2_SUMMARY = 25,

	// Error state
	PERMANENT_ERROR = 26
};

//=================================================================================================
// Local variables
//=================================================================================================

static top_level_fsm_states TopLevelFsmState = top_level_fsm_states::UNINITIALIZED;
static top_level_fsm_states PreviousTopLevelFsmState = top_level_fsm_states::UNINITIALIZED;
static top_level_fsm_states AnotherPreviousTopLevelFsmState = top_level_fsm_states::UNINITIALIZED;

//=================================================================================================
// Local function prototypes
//=================================================================================================

static top_level_fsm_states getDifferentPreviousState();
static void topLevelFsmPlaceOrder(single_order_code NewCommand, int16_t Argument,
                                  top_level_fsm_states NextStateOnSuccess);
static bool checkResponseAndJumpOnFailure(top_level_fsm_states NewStateOnFailure);
static void topLevelCommonCommand(top_level_fsm_states NextStateOnFailureBeforeCommand, single_order_code NewCommand,
                                  int16_t Argument, top_level_fsm_states NextStateAfterCommand);
static void inescapablePauseThenCommandAndJump(uint16_t PauseTicksMax, single_order_code NewCommand, int16_t Argument,
                                               top_level_fsm_states NextState);
static void topLevelFsmTakeUpNewOrder();

static void topLevelFsmUninitialized();
static void topLevelFsmRestBreakState();
static void topLevelFsmPowerOnSummaryState();
static void topLevelFsmPowerOffSummaryState();
static void topLevelFsmSetpoint1CheckingChannelState();
static void topLevelFsmSetpoint1SummaryState();
static void topLevelFsmSetpoint2CheckingChannelState();
static void topLevelFsmSetpoint2SummaryState();

//=================================================================================================
// Global function definitions
//=================================================================================================

void initializeTopLevelFsm() { TopLevelFsmState = top_level_fsm_states::UNINITIALIZED; }

void topLevelFsmTick(bool TerminationSignal) {
	if (TerminationSignal) {
		return;
	}

	usart_low_level_error ErrorCode;
	rstl_master_fsm_state RstlMasterState = getRstlMasterState(ErrorCode);
	ReceivedUsartErrorCode.store(ErrorCode, std::memory_order_release);
	if (RstlMasterState == rstl_master_fsm_state::CRITICAL_ERROR) {
		TopLevelFsmState = top_level_fsm_states::PERMANENT_ERROR;
	}

	switch (TopLevelFsmState) {

		// Initialization states

	case top_level_fsm_states::UNINITIALIZED:
		topLevelFsmUninitialized();
		break;

	case top_level_fsm_states::GETTING_VERSION:
		topLevelCommonCommand(top_level_fsm_states::OPTIONAL_INITIAL_PAUSE, single_order_code::INQUIRY_ST, 0,
		                      top_level_fsm_states::CHECKING_STATUS);
		break;

	case top_level_fsm_states::OPTIONAL_INITIAL_PAUSE:
		inescapablePauseThenCommandAndJump(OPTIONAL_INITIAL_PAUSE_TICKS, single_order_code::NO_ORDER, 0,
		                                   top_level_fsm_states::UNINITIALIZED);
		break;

		// Monitoring-only states

	case top_level_fsm_states::OPTIONAL_IDLE_PAUSE:
		inescapablePauseThenCommandAndJump(OPTIONAL_IDLE_PAUSE_TICKS, single_order_code::INQUIRY_ST, 0,
		                                   top_level_fsm_states::CHECKING_STATUS);
		break;

	case top_level_fsm_states::CHECKING_STATUS: {
		bool SuccessfulResponse = checkResponseAndJumpOnFailure(top_level_fsm_states::OPTIONAL_IDLE_PAUSE);
		if (SuccessfulResponse) {
			int16_t ReceivedMainPowerStateValue = getReceivedNumericalData();
			ReceivedMainPowerState.store(static_cast<main_power_state>(ReceivedMainPowerStateValue),
			                             std::memory_order_release);
			AwakeGuiRefresh = true;
			topLevelFsmPlaceOrder(single_order_code::SET_Z, 1, top_level_fsm_states::SELECTING_CHANNEL_1);
		}
	} break;

	case top_level_fsm_states::SELECTING_CHANNEL_1: {
		topLevelCommonCommand(top_level_fsm_states::OPTIONAL_IDLE_PAUSE, single_order_code::INQUIRY_Z, 0,
		                      top_level_fsm_states::CHECKING_CHANNEL_1);
	} break;

	case top_level_fsm_states::CHECKING_CHANNEL_1: {
		bool SuccessfulResponse = checkResponseAndJumpOnFailure(top_level_fsm_states::OPTIONAL_IDLE_PAUSE);
		if (SuccessfulResponse) {
			int16_t Value = getReceivedNumericalData();
			if (Value != 1) {
				TopLevelFsmState = top_level_fsm_states::OPTIONAL_IDLE_PAUSE;
			}
			else {
				topLevelFsmPlaceOrder(single_order_code::INQUIRY_PC, 0, top_level_fsm_states::GETTING_SETPOINT_1);
			}
		}
	} break;

	case top_level_fsm_states::GETTING_SETPOINT_1: {
		bool SuccessfulResponse = checkResponseAndJumpOnFailure(top_level_fsm_states::OPTIONAL_IDLE_PAUSE);
		if (SuccessfulResponse) {
			int16_t Value = getReceivedNumericalData();
			ReceivedSetpoint1.store(Value, std::memory_order_release);

			topLevelFsmPlaceOrder(single_order_code::SET_Z, 2, top_level_fsm_states::SELECTING_CHANNEL_2);
		}
	} break;

	case top_level_fsm_states::SELECTING_CHANNEL_2: {
		topLevelCommonCommand(top_level_fsm_states::OPTIONAL_IDLE_PAUSE, single_order_code::INQUIRY_Z, 0,
		                      top_level_fsm_states::CHECKING_CHANNEL_2);
	} break;

	case top_level_fsm_states::CHECKING_CHANNEL_2: {
		bool SuccessfulResponse = checkResponseAndJumpOnFailure(top_level_fsm_states::OPTIONAL_IDLE_PAUSE);
		if (SuccessfulResponse) {
			int16_t Value = getReceivedNumericalData();
			if (Value != 2) {
				TopLevelFsmState = top_level_fsm_states::OPTIONAL_IDLE_PAUSE;
			}
			else {
				topLevelFsmPlaceOrder(single_order_code::INQUIRY_PC, 0, top_level_fsm_states::GETTING_SETPOINT_2);
			}
		}
	} break;

	case top_level_fsm_states::GETTING_SETPOINT_2: {
		bool SuccessfulResponse = checkResponseAndJumpOnFailure(top_level_fsm_states::OPTIONAL_IDLE_PAUSE);
		if (SuccessfulResponse) {
			int16_t Value = getReceivedNumericalData();
			ReceivedSetpoint2.store(Value, std::memory_order_release);

			topLevelFsmPlaceOrder(single_order_code::SET_Z, 2, top_level_fsm_states::REST_BREAK);
		}
	} break;

	case top_level_fsm_states::REST_BREAK:
		topLevelFsmRestBreakState();
		break;

		// User interaction states on the 'power on' event

	case top_level_fsm_states::POWER_ON_EXECUTING:
		topLevelCommonCommand(top_level_fsm_states::POWER_ON_SUMMARY, single_order_code::INQUIRY_ST, 0,
		                      top_level_fsm_states::POWER_ON_CHECKING);
		break;

	case top_level_fsm_states::POWER_ON_CHECKING:
		topLevelCommonCommand(top_level_fsm_states::POWER_ON_SUMMARY, single_order_code::INQUIRY_ST, 0,
		                      top_level_fsm_states::POWER_ON_SUMMARY);
		break;

	case top_level_fsm_states::POWER_ON_SUMMARY:
		topLevelFsmPowerOnSummaryState();
		break;

		// User interaction states on the 'power off' event

	case top_level_fsm_states::POWER_OFF_EXECUTING:
		topLevelCommonCommand(top_level_fsm_states::POWER_OFF_SUMMARY, single_order_code::INQUIRY_ST, 0,
		                      top_level_fsm_states::POWER_OFF_CHECKING);
		break;

	case top_level_fsm_states::POWER_OFF_CHECKING:
		topLevelCommonCommand(top_level_fsm_states::POWER_OFF_SUMMARY, single_order_code::INQUIRY_ST, 0,
		                      top_level_fsm_states::POWER_OFF_SUMMARY);
		break;

	case top_level_fsm_states::POWER_OFF_SUMMARY:
		topLevelFsmPowerOffSummaryState();
		break;

		// User interaction states on the 'change setpoint 1' event

	case top_level_fsm_states::SETPOINT_1_SELECTING_CHANNEL:
		topLevelCommonCommand(top_level_fsm_states::SETPOINT_1_SUMMARY, single_order_code::INQUIRY_Z, 0,
		                      top_level_fsm_states::SETPOINT_1_CHECKING_CHANNEL);
		break;

	case top_level_fsm_states::SETPOINT_1_CHECKING_CHANNEL:
		topLevelFsmSetpoint1CheckingChannelState();
		break;

	case top_level_fsm_states::SETPOINT_1_EXECUTING:
		topLevelCommonCommand(top_level_fsm_states::SETPOINT_1_SUMMARY, single_order_code::INQUIRY_PC, 0,
		                      top_level_fsm_states::SETPOINT_1_SUMMARY);
		break;

	case top_level_fsm_states::SETPOINT_1_SUMMARY:
		topLevelFsmSetpoint1SummaryState();
		break;

		// User interaction states on the 'change setpoint 2' event

	case top_level_fsm_states::SETPOINT_2_SELECTING_CHANNEL:
		topLevelCommonCommand(top_level_fsm_states::SETPOINT_2_SUMMARY, single_order_code::INQUIRY_Z, 0,
		                      top_level_fsm_states::SETPOINT_2_CHECKING_CHANNEL);
		break;

	case top_level_fsm_states::SETPOINT_2_CHECKING_CHANNEL:
		topLevelFsmSetpoint2CheckingChannelState();
		break;

	case top_level_fsm_states::SETPOINT_2_EXECUTING:
		topLevelCommonCommand(top_level_fsm_states::SETPOINT_2_SUMMARY, single_order_code::INQUIRY_PC, 0,
		                      top_level_fsm_states::SETPOINT_2_SUMMARY);
		break;

	case top_level_fsm_states::SETPOINT_2_SUMMARY:
		topLevelFsmSetpoint2SummaryState();
		break;

		// Error state

	case top_level_fsm_states::PERMANENT_ERROR:
		if (TopLevelFsmState != PreviousTopLevelFsmState) {
			AwakeGuiRefresh = true;
			std::cout << "PERMANENT ERROR ENCOUNTERED" << '\n';
		}
		break;

	default:
		break;
	}

	// temporary measurement value simulation
	int16_t Sample1;
	int16_t Sample2;
	Sample1 = ReceivedSetpoint1.load(std::memory_order_acquire);
	Sample2 = ReceivedSetpoint2.load(std::memory_order_acquire);
#if 0 // temporary; TODO: measurement value display
	double RandomNumber;
	RandomNumber = (drand48() - 0.5) + (drand48() - 0.5) + (drand48() - 0.5);
	static double FiteredValue1 = 0.0;
	FiteredValue1 = 0.99999 * FiteredValue1 + 0.07 * RandomNumber;
	Sample1 += (int16_t)std::round(FiteredValue1);

	RandomNumber = (drand48() - 0.5) + (drand48() - 0.5) + (drand48() - 0.5);
	static double FiteredValue2 = 0.0;
	FiteredValue2 = 0.99999 * FiteredValue2 + 0.07 * RandomNumber;
	Sample2 += (int16_t)std::round(FiteredValue2);
#endif
	MeasuredSample1.store(Sample1, std::memory_order_release);
	MeasuredSample2.store(Sample2, std::memory_order_release);

#if 0 // show top-level FSM state changes for debugging purposes
	printTopLevelChanges(static_cast<uint8_t>(PreviousTopLevelFsmState), static_cast<uint8_t>(TopLevelFsmState));
#endif
	if (TopLevelFsmState != PreviousTopLevelFsmState) {
		AnotherPreviousTopLevelFsmState = PreviousTopLevelFsmState;
	}
	PreviousTopLevelFsmState = TopLevelFsmState;
}

//=================================================================================================
// Local function definitions
//=================================================================================================

static top_level_fsm_states getDifferentPreviousState() {
	if (PreviousTopLevelFsmState != TopLevelFsmState) {
		return PreviousTopLevelFsmState;
	}
	return AnotherPreviousTopLevelFsmState;
}

static void topLevelFsmPlaceOrder(single_order_code NewCommand, int16_t Argument,
                                  top_level_fsm_states NextStateOnSuccess) {
	order_with_argument NewOrder;
	NewOrder.OrderCode = NewCommand;
	NewOrder.Argument = Argument;
	bool Success = placeRstlOrder(NewOrder);
	if (Success) {
		TopLevelFsmState = NextStateOnSuccess;
		return;
	}
	TopLevelFsmState = top_level_fsm_states::PERMANENT_ERROR; // Internal error or USART error
}

/// @brief Checks the response and jumps to the failure state if necessary
/// @param NewStateOnFailure new state to jump to on failure
/// @return True if the response is ready and successful, false otherwise
static bool checkResponseAndJumpOnFailure(top_level_fsm_states NewStateOnFailure) {
	if (getOrderProcessingState() != order_processing_state::READY) {
		return false;
	}

	if (!getIsResponseSuccessful()) {
		TopLevelFsmState = NewStateOnFailure;
		updateCommunicationQuality(-1);
		return false;
	}
	updateCommunicationQuality(1);
	return true;
}

static void topLevelCommonCommand(top_level_fsm_states NextStateOnFailureBeforeCommand, single_order_code NewCommand,
                                  int16_t Argument, top_level_fsm_states NextStateAfterCommand) {
	if (getOrderProcessingState() != order_processing_state::READY) {
		return;
	}

	if (!getIsResponseSuccessful()) {
		TopLevelFsmState = NextStateOnFailureBeforeCommand;
		updateCommunicationQuality(-1);
		return;
	}

	topLevelFsmPlaceOrder(NewCommand, Argument, NextStateAfterCommand);
	updateCommunicationQuality(1);
}

static void inescapablePauseThenCommandAndJump(uint16_t PauseTicksMax, single_order_code NewCommand, int16_t Argument,
                                               top_level_fsm_states NextState) {
	static uint16_t PauseCounter = 0;

	if (TopLevelFsmState != PreviousTopLevelFsmState) {
		PauseCounter = 0; // Redundant reset
	}

	if (getOrderProcessingState() != order_processing_state::READY) {
		return;
	}

	if (PauseCounter < PauseTicksMax) {
		PauseCounter++;
		return;
	}
	PauseCounter = 0; // Reset after completing the pause
	updateCommunicationQuality(-10);

	if (single_order_code::NO_ORDER == NewCommand) {
		TopLevelFsmState = NextState;
		return;
	}

	topLevelFsmPlaceOrder(NewCommand, Argument, NextState);
}

static void topLevelFsmTakeUpNewOrder() {
	if (CommandToBeSentPowerOn.load(std::memory_order_acquire)) {
		topLevelFsmPlaceOrder(single_order_code::SET_POWER, 1, top_level_fsm_states::POWER_ON_EXECUTING);
		CommandToBeSentPowerOn.store(false, std::memory_order_release);
		return;
	}
	if (CommandToBeSentPowerOff.load(std::memory_order_acquire)) {
		topLevelFsmPlaceOrder(single_order_code::SET_POWER, 0, top_level_fsm_states::POWER_OFF_EXECUTING);
		CommandToBeSentPowerOff.store(false, std::memory_order_release);
		return;
	}
	if (CommandToBeSentSetpoint1.load(std::memory_order_acquire)) {
		topLevelFsmPlaceOrder(single_order_code::SET_Z, 1, top_level_fsm_states::SETPOINT_1_SELECTING_CHANNEL);
		CommandToBeSentSetpoint1.store(false, std::memory_order_release);
		return;
	}
	if (CommandToBeSentSetpoint2.load(std::memory_order_acquire)) {
		topLevelFsmPlaceOrder(single_order_code::SET_Z, 2, top_level_fsm_states::SETPOINT_2_SELECTING_CHANNEL);
		CommandToBeSentSetpoint2.store(false, std::memory_order_release);
		return;
	}
}

static void topLevelFsmUninitialized() {
	assert(getOrderProcessingState() == order_processing_state::READY);
	topLevelFsmPlaceOrder(single_order_code::INQUIRY_VERSION, 0, top_level_fsm_states::GETTING_VERSION);
}

static void topLevelFsmRestBreakState() {
	static bool IsResponseChecked;
	static uint16_t RestBreakCounter = 0;

	assert(getDifferentPreviousState() == top_level_fsm_states::GETTING_SETPOINT_2);

	if (TopLevelFsmState != PreviousTopLevelFsmState) {
		RestBreakCounter = 0;
		IsResponseChecked = false;
	}

	if (getOrderProcessingState() != order_processing_state::READY) {
		return;
	}

	if (!IsResponseChecked) {
		IsResponseChecked = true;
		if (!getIsResponseSuccessful()) {
			TopLevelFsmState = top_level_fsm_states::OPTIONAL_IDLE_PAUSE;
			return;
		}
	}

	bool IsNewOrderReady = CommandToBeSentPowerOn.load(std::memory_order_acquire) ||
	                       CommandToBeSentPowerOff.load(std::memory_order_acquire) ||
	                       CommandToBeSentSetpoint1.load(std::memory_order_acquire) ||
	                       CommandToBeSentSetpoint2.load(std::memory_order_acquire);

	if (IsNewOrderReady) {
		RestBreakCounter = 0; // Reset the rest break counter when a new order is ready
		topLevelFsmTakeUpNewOrder();
	}

	if (RestBreakCounter < REST_BREAK_TICKS) {
		RestBreakCounter++;
		return;
	}
	RestBreakCounter = 0;
	topLevelFsmPlaceOrder(single_order_code::INQUIRY_ST, 0, top_level_fsm_states::CHECKING_STATUS);
}

static void topLevelFsmPowerOnSummaryState() {
	if (getOrderProcessingState() != order_processing_state::READY) {
		return;
	}

	top_level_fsm_states PreviousDifferentState = getDifferentPreviousState();
	if (top_level_fsm_states::POWER_ON_EXECUTING == PreviousDifferentState) {
		// Pause after failure related to power on command
		inescapablePauseThenCommandAndJump(OPTIONAL_IDLE_PAUSE_TICKS, single_order_code::SET_POWER, 1,
		                                   top_level_fsm_states::POWER_ON_EXECUTING);
		return;
	}
	assert(top_level_fsm_states::POWER_ON_CHECKING == PreviousDifferentState);

	if (!getIsResponseSuccessful()) {
		// Pause after failure related to check status command
		inescapablePauseThenCommandAndJump(OPTIONAL_IDLE_PAUSE_TICKS, single_order_code::SET_POWER, 1,
		                                   top_level_fsm_states::POWER_ON_EXECUTING);
		return;
	}
	int16_t ReceivedData = getReceivedNumericalData();
	main_power_state ReceivedMainPowerStateValue = static_cast<main_power_state>(ReceivedData);
	assert(ReceivedMainPowerStateValue < main_power_state::UNDEFINED);
	if (ReceivedMainPowerStateValue != main_power_state::RISING) {
		// Pause after failure related to check status command
		inescapablePauseThenCommandAndJump(OPTIONAL_IDLE_PAUSE_TICKS, single_order_code::SET_POWER, 1,
		                                   top_level_fsm_states::POWER_ON_EXECUTING);
		return;
	}

	// If we reach this point, the power is rising as expected

	ReceivedMainPowerState.store(ReceivedMainPowerStateValue, std::memory_order_release);
	AwakeGuiRefresh = true;
	topLevelFsmPlaceOrder(single_order_code::INQUIRY_ST, 0, top_level_fsm_states::CHECKING_STATUS);
}

static void topLevelFsmPowerOffSummaryState() {
	if (getOrderProcessingState() != order_processing_state::READY) {
		return;
	}

	top_level_fsm_states PreviousDifferentState = getDifferentPreviousState();
	if (top_level_fsm_states::POWER_OFF_EXECUTING == PreviousDifferentState) {
		// Pause after failure related to power off command
		inescapablePauseThenCommandAndJump(OPTIONAL_IDLE_PAUSE_TICKS, single_order_code::SET_POWER, 0,
		                                   top_level_fsm_states::POWER_OFF_EXECUTING);
		return;
	}
	assert(top_level_fsm_states::POWER_OFF_CHECKING == PreviousDifferentState);

	if (!getIsResponseSuccessful()) {
		// Pause after failure related to check status command
		inescapablePauseThenCommandAndJump(OPTIONAL_IDLE_PAUSE_TICKS, single_order_code::SET_POWER, 0,
		                                   top_level_fsm_states::POWER_OFF_EXECUTING);
		return;
	}
	int16_t ReceivedData = getReceivedNumericalData();
	main_power_state ReceivedMainPowerStateValue = static_cast<main_power_state>(ReceivedData);
	assert(ReceivedMainPowerStateValue < main_power_state::UNDEFINED);
	if (ReceivedMainPowerStateValue != main_power_state::FALLING) {
		// Pause after failure related to check status command
		inescapablePauseThenCommandAndJump(OPTIONAL_IDLE_PAUSE_TICKS, single_order_code::SET_POWER, 0,
		                                   top_level_fsm_states::POWER_OFF_EXECUTING);
		return;
	}

	// If we reach this point, the power is falling as expected

	ReceivedMainPowerState.store(ReceivedMainPowerStateValue, std::memory_order_release);
	AwakeGuiRefresh = true;

	// Jump to the monitoring-only sequence
	topLevelFsmPlaceOrder(single_order_code::INQUIRY_ST, 0, top_level_fsm_states::CHECKING_STATUS);
}

static void topLevelFsmSetpoint1CheckingChannelState() {
	if (getOrderProcessingState() != order_processing_state::READY) {
		return;
	}

	top_level_fsm_states PreviousDifferentState = getDifferentPreviousState();
	assert(top_level_fsm_states::SETPOINT_1_SELECTING_CHANNEL == PreviousDifferentState);

	if (!getIsResponseSuccessful()) {
		// Pause after failure
		inescapablePauseThenCommandAndJump(OPTIONAL_IDLE_PAUSE_TICKS, single_order_code::SET_Z, 1,
		                                   top_level_fsm_states::SETPOINT_1_SELECTING_CHANNEL);
		return;
	}
	int16_t ReceivedData = getReceivedNumericalData();
	assert((ReceivedData >= 0) && (ReceivedData <= PSU_NUMBER_OF_CHANNELS));
	if (ReceivedData != 1) {
		// Pause after failure
		inescapablePauseThenCommandAndJump(OPTIONAL_IDLE_PAUSE_TICKS, single_order_code::SET_Z, 1,
		                                   top_level_fsm_states::SETPOINT_1_SELECTING_CHANNEL);
		return;
	}

	// If we reach this point, the channel selection is successful

	topLevelFsmPlaceOrder(single_order_code::SET_PC, ValueToBeSentSetpoint1.load(std::memory_order_acquire),
	                      top_level_fsm_states::SETPOINT_1_EXECUTING);
}

static void topLevelFsmSetpoint1SummaryState() {
	if (getOrderProcessingState() != order_processing_state::READY) {
		return;
	}

	single_order_code RecentOrder = getRecentOrder();
	int16_t ReceivedData = getReceivedNumericalData();
	if ((RecentOrder != single_order_code::INQUIRY_PC) || !getIsResponseSuccessful() ||
	    (ReceivedData != ValueToBeSentSetpoint1.load(std::memory_order_acquire))) {
		// Pause after failure
		inescapablePauseThenCommandAndJump(OPTIONAL_IDLE_PAUSE_TICKS, single_order_code::SET_Z, 1,
		                                   top_level_fsm_states::SETPOINT_1_SELECTING_CHANNEL);
		return;
	}

	ReceivedSetpoint1.store(ReceivedData, std::memory_order_release);

	// Jump to the monitoring-only sequence
	topLevelFsmPlaceOrder(single_order_code::INQUIRY_ST, 0, top_level_fsm_states::CHECKING_STATUS);
}

static void topLevelFsmSetpoint2CheckingChannelState() {
	if (getOrderProcessingState() != order_processing_state::READY) {
		return;
	}

	top_level_fsm_states PreviousDifferentState = getDifferentPreviousState();
	assert(top_level_fsm_states::SETPOINT_2_SELECTING_CHANNEL == PreviousDifferentState);

	if (!getIsResponseSuccessful()) {
		// Pause after failure
		inescapablePauseThenCommandAndJump(OPTIONAL_IDLE_PAUSE_TICKS, single_order_code::SET_Z, 2,
		                                   top_level_fsm_states::SETPOINT_2_SELECTING_CHANNEL);
		return;
	}
	int16_t ReceivedData = getReceivedNumericalData();
	assert((ReceivedData >= 0) && (ReceivedData <= PSU_NUMBER_OF_CHANNELS));
	if (ReceivedData != 2) {
		// Pause after failure
		inescapablePauseThenCommandAndJump(OPTIONAL_IDLE_PAUSE_TICKS, single_order_code::SET_Z, 2,
		                                   top_level_fsm_states::SETPOINT_2_SELECTING_CHANNEL);
		return;
	}

	// If we reach this point, the channel selection is successful

	topLevelFsmPlaceOrder(single_order_code::SET_PC, ValueToBeSentSetpoint2.load(std::memory_order_acquire),
	                      top_level_fsm_states::SETPOINT_2_EXECUTING);
}

static void topLevelFsmSetpoint2SummaryState() {
	if (getOrderProcessingState() != order_processing_state::READY) {
		return;
	}

	single_order_code RecentOrder = getRecentOrder();
	int16_t ReceivedData = getReceivedNumericalData();
	if ((RecentOrder != single_order_code::INQUIRY_PC) || !getIsResponseSuccessful() ||
	    (ReceivedData != ValueToBeSentSetpoint2.load(std::memory_order_acquire))) {
		// Pause after failure
		inescapablePauseThenCommandAndJump(OPTIONAL_IDLE_PAUSE_TICKS, single_order_code::SET_Z, 2,
		                                   top_level_fsm_states::SETPOINT_2_SELECTING_CHANNEL);
		return;
	}

	ReceivedSetpoint2.store(ReceivedData, std::memory_order_release);

	// Jump to the monitoring-only sequence
	topLevelFsmPlaceOrder(single_order_code::INQUIRY_ST, 0, top_level_fsm_states::CHECKING_STATUS);
}
