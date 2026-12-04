/// @file multithread_resources.cpp
/// @brief Shared data between FLTK thread and the peripheral thread.

#include "multithread_resources.h"
#include <cstdint> // for uint16_t
#include <string>

//=================================================================================================
// Global variables
//=================================================================================================

std::atomic<bool> VerboseMode{false};

std::atomic<uint8_t> StatusLevelForGui{DEFAULT_STATUS_LEVEL_FOR_GUI};

std::string ThisApplicationDirectory;

std::string ConfigurationFilePath;

std::atomic<main_power_state> ReceivedMainPowerState{main_power_state::UNDEFINED};
std::atomic<usart_low_level_error> ReceivedUsartErrorCode{usart_low_level_error::NO_ERROR};
std::atomic<uint8_t> ReceivedCommunicationQuality{100};
std::atomic<uint8_t> ReceivedTotalCommunicationQuality{100};

std::atomic<int16_t> ReceivedSetpoint1{0};
std::atomic<bool> IsFreshReceivedSetpoint1{false};
std::atomic<int16_t> ReceivedSetpoint2{0};
std::atomic<bool> IsFreshReceivedSetpoint2{false};

char ReceivedVersionString[40];
std::atomic<bool> IsFreshReceivedVersionString{false};

char ReceivedStatusString[50];
std::atomic<bool> IsFreshReceivedStatusString{false};

std::atomic<bool> CommandToBeSentPowerOn{false};
std::atomic<bool> CommandToBeSentPowerOff{false};

std::atomic<bool> CommandToBeSentSetpoint1{false};
std::atomic<int16_t> ValueToBeSentSetpoint1{0};
std::atomic<bool> CommandToBeSentSetpoint2{false};
std::atomic<int16_t> ValueToBeSentSetpoint2{0};
