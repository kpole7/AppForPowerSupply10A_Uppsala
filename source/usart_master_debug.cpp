/// @file usart_master_debug.cpp
/// @brief Debugging utilities for the USART master module

#include <cassert>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <string>

#include "debug_tools.h"
#include "modified_rstl_master.h"
#include "settings_file.h"
#include "usart_master.h"
#include "usart_master_debug.h"

static auto TimeReference = std::chrono::high_resolution_clock::now();

static const order_with_argument MyOrders[26] = {
    {single_order_code::INQUIRY_POWER, 0},   // a
    {single_order_code::INQUIRY_Z, 0},       // b
    {single_order_code::INQUIRY_PC, 0},      // c
    {single_order_code::INQUIRY_ST, 0},      // d
    {single_order_code::INQUIRY_VERSION, 0}, // e
    {single_order_code::RESET_ERRORS, 0},    // f
    {single_order_code::SET_POWER, 1},       // g
    {single_order_code::SET_POWER, 0},       // h
    {single_order_code::SET_Z, 1},           // i
    {single_order_code::SET_Z, 2},           // j
    {single_order_code::SET_PC, 0},          // k
    {single_order_code::SET_PC, 100},        // l
    {single_order_code::SET_PC, 200},        // m
    {single_order_code::SET_PC, 10},         // n
    {single_order_code::SET_PC, 70},         // o
    {single_order_code::SET_PC, 59},         // p
    {single_order_code::SET_PC, 170},        // q
    {single_order_code::SET_PC, 999},        // r
    {single_order_code::SET_PC, 1000},       // s
    {single_order_code::SET_PC, -100},       // t
    {single_order_code::SET_PC, -200},       // u
    {single_order_code::SET_PC, -10},        // v
    {single_order_code::SET_PC, -70},        // w
    {single_order_code::SET_PC, -59},        // x
    {single_order_code::SET_PC, -170},       // y
    {single_order_code::SET_PC, -1000}       // z
};

void printResults(bool IsResponseSuccessful, int16_t ValueReturnedInResponse, const char *EssentialResponsePtr,
                  uint8_t EssentialResponseLength) {
#if 0 // show USART master response results for debugging purposes
	std::cout << "Response success: " << (IsResponseSuccessful ? "Yes" : "No") << " ";
	std::cout << "Value returned in response: " << ValueReturnedInResponse;
	if (nullptr != EssentialResponsePtr) {
		std::cout << "    Essential response: [";
		for (uint8_t i = 0; i < EssentialResponseLength; ++i) {
			std::cout << EssentialResponsePtr[i];
		}
		std::cout << "]";
	}
	std::cout << "\n";
#else
	(void)IsResponseSuccessful;
	(void)ValueReturnedInResponse;
	(void)EssentialResponsePtr;
	(void)EssentialResponseLength;
#endif
}

void usartMasterDebuggingInitialize() { registerRstlCallback(printResults); }

char UsartLowLevelStateTexts[4][15] = {"Uninitialized", "Open", "Error"};

char RstlMasterFsmStateTexts[6][16] = {"Uninitialized", "IdleAndSend", "WaitForResponse",
                                       "Receive",       "Noise",       "CriticalError"};

char OrderProcessingStateTexts[5][21] = {"NotReady", "Ready", "Placed", "InProgress", "Completed"};

char SingleCommandFsmStateTexts[10][21] = {
    "Uninitialized", "Closed", "Idle", "WaitingForResponse", "Receiving", "CriticalError", "NonCriticalError"};

char TopLevelFsmStateTexts[29][26] = {"Uninitialized",
                                      "GettingVersion",
                                      "OptionalInitialPause",
                                      "OptionalIdlePause",
                                      "CheckingStatus",
                                      "SelectingChannel1",
                                      "CheckingChannel1",
                                      "GettingSetpoint1",
                                      "SelectingChannel2",
                                      "CheckingChannel2",
                                      "GettingSetpoint2",
                                      "RestBreak",
                                      "PowerOnExecuting",
                                      "PowerOnChecking",
                                      "PowerOnSummary",
                                      "PowerOffExecuting",
                                      "PowerOffChecking",
                                      "PowerOffSummary",
                                      "Setpoint1SelectingChannel",
                                      "Setpoint1CheckingChannel",
                                      "Setpoint1Executing",
                                      "Setpoint1Checking",
                                      "Setpoint1Summary",
                                      "Setpoint2SelectingChannel",
                                      "Setpoint2CheckingChannel",
                                      "Setpoint2Executing",
                                      "Setpoint2Checking",
                                      "Setpoint2Summary",
                                      "PermanentError"};

char *TopLevelFsmStateTextPtr = &TopLevelFsmStateTexts[0][0];

/// @brief Handles a single tick of peripheral operations.
/// @param PressedKey the key that was pressed by the user
/// @callgraph
/// @callergraph
void usartMasterDebuggingTick(int PressedKey) {
	if ((PressedKey >= 'a') && (PressedKey <= 'z')) {
		int Index = static_cast<int>(PressedKey - 'a');
		bool Success = placeRstlOrder(MyOrders[Index]);
		std::cout << "Order placement success: " << (Success ? "Yes" : "No") << '\n';
	}

	switch (PressedKey) {
	case 'T':
		TimeReference = std::chrono::high_resolution_clock::now();
		break;

	case 'S':
		std::cout << "LongestTimeTicsBehindSchedule=" << LongestTimeTicsBehindSchedule << '\n';
		break;

	default:
		break;
	}
}

/// @callgraph
/// @callergraph
void printStateChanges(low_level_usart *UsartPtr, rstl_master_fsm_state FsmState,
                       order_processing_state OrderProcessingState, const char *UserEventName) {
	if (nullptr == UsartPtr) {
		return;
	}
	static usart_low_level_state LastState = usart_low_level_state::UNINITIALIZED;
	static usart_low_level_error LastErrorCode = usart_low_level_error::NO_ERROR;
	static rstl_master_fsm_state LastFsmState = rstl_master_fsm_state::UNINITIALIZED;
	static order_processing_state LastOrderProcessingState = order_processing_state::NOT_READY;
	bool StateChanged = (LastState != UsartPtr->getState());
	bool ErrorChanged = (LastErrorCode != UsartPtr->getErrorCode());
	bool FsmStateChanged = (LastFsmState != FsmState);
	bool OrderProcessingChanged = (LastOrderProcessingState != OrderProcessingState);
	bool UserEventOccurred = (nullptr != UserEventName);
	bool AnyChange = (StateChanged || ErrorChanged || FsmStateChanged || UserEventOccurred || OrderProcessingChanged);

	if (AnyChange) {
		auto TimeNow = std::chrono::high_resolution_clock::now();
		auto TimeSinceReference =
		    std::chrono::duration_cast<std::chrono::milliseconds>(TimeNow - TimeReference).count();
		std::cout << formatElapsedTime(TimeSinceReference) << " ";
	}

	if (StateChanged) {
		std::cout << "L-L State [" << UsartLowLevelStateTexts[static_cast<int>(LastState)] << "] -> ["
		          << UsartLowLevelStateTexts[static_cast<int>(UsartPtr->getState())] << "]  ";
	}
	else {
		if (AnyChange) {
			std::cout << "L-L State [[" << UsartLowLevelStateTexts[static_cast<int>(LastState)] << "]]  ";
		}
	}
	if (ErrorChanged) {
		std::cout << "Error [" << static_cast<int>(LastErrorCode) << "] -> ["
		          << static_cast<int>(UsartPtr->getErrorCode()) << "]";
	}
	else {
		if (AnyChange) {
			std::cout << "Error [[" << static_cast<int>(LastErrorCode) << "]]  ";
		}
	}
	if (FsmStateChanged) {
		std::cout << "FSM state [" << RstlMasterFsmStateTexts[static_cast<int>(LastFsmState)] << "] -> ["
		          << RstlMasterFsmStateTexts[static_cast<int>(FsmState)] << "]";
	}
	else {
		if (AnyChange) {
			std::cout << "FSM state [[" << SingleCommandFsmStateTexts[static_cast<int>(LastFsmState)] << "]]";
		}
	}
	if (OrderProcessingChanged) {
		std::cout << "  Order [" << OrderProcessingStateTexts[static_cast<int>(LastOrderProcessingState)] << "] -> ["
		          << OrderProcessingStateTexts[static_cast<int>(OrderProcessingState)] << "]";
	}
	else {
		if (AnyChange) {
			std::cout << "Order [[" << OrderProcessingStateTexts[static_cast<int>(LastOrderProcessingState)] << "]]";
		}
	}

	if (UserEventOccurred) {
		std::cout << "  (" << UserEventName << ')';
	}

	if (AnyChange) {
		std::cout << '\n';
	}

	LastState = UsartPtr->getState();
	LastErrorCode = UsartPtr->getErrorCode();
	LastFsmState = FsmState;
	LastOrderProcessingState = OrderProcessingState;
}

void printTopLevelChanges(uint8_t StateIndex1, uint8_t StateIndex2) {
	uint8_t MaxIndex = static_cast<uint8_t>(sizeof(TopLevelFsmStateTexts) / sizeof(TopLevelFsmStateTexts[0]));
	if ((StateIndex1 == StateIndex2) || (StateIndex1 >= MaxIndex) || (StateIndex2 >= MaxIndex)) {
		return;
	}
	auto TimeNow = std::chrono::high_resolution_clock::now();
	auto TimeSinceReference = std::chrono::duration_cast<std::chrono::milliseconds>(TimeNow - TimeReference).count();
	std::cout << formatElapsedTime(TimeSinceReference) << " ";
	std::cout << "Top-level State [" << TopLevelFsmStateTexts[StateIndex1] << "] -> ["
	          << TopLevelFsmStateTexts[StateIndex2] << "]\n";
}
