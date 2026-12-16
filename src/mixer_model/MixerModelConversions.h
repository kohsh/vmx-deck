/**
 * @file MixerModelConversions.h
 * @ingroup vmxdeck_mixer_model
 * @brief vmx enum to `vmxdeck::mixer_model` enum conversions.
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <vmx/AudioDevice.h>
#include <vmx/AudioSession.h>
#include <vmxdeck/mixer_model/MixerModelTypes.h>

namespace vmxdeck::mixer_model
{

/** @brief Maps a vmx device state. */
inline DeviceState
toLocalDeviceState(
    vmx::AudioDevice::State state
)
{
    switch (state)
    {
        case vmx::AudioDevice::State::Active: return DeviceState::Active;
        case vmx::AudioDevice::State::Disabled: return DeviceState::Disabled;
        case vmx::AudioDevice::State::NotPresent:
            return DeviceState::NotPresent;
        case vmx::AudioDevice::State::Unplugged: return DeviceState::Unplugged;
        case vmx::AudioDevice::State::Unknown:
        default: return DeviceState::Unknown;
    }
}

/** @brief Maps a vmx session state. */
inline SessionState
toLocalSessionState(
    vmx::AudioSession::State state
)
{
    switch (state)
    {
        case vmx::AudioSession::State::Active: return SessionState::Active;
        case vmx::AudioSession::State::Inactive: return SessionState::Inactive;
        case vmx::AudioSession::State::Expired: return SessionState::Expired;
        case vmx::AudioSession::State::Unknown:
        default: return SessionState::Unknown;
    }
}

/** @brief Maps a vmx session control capability. */
inline ControlCapability
toLocalControlCapability(
    vmx::AudioSession::ControlCapability capability
)
{
    switch (capability)
    {
        case vmx::AudioSession::ControlCapability::Full:
            return ControlCapability::Full;
        case vmx::AudioSession::ControlCapability::PendingAuthorization:
            return ControlCapability::PendingAuthorization;
        case vmx::AudioSession::ControlCapability::Unsupported:
        default: return ControlCapability::Unsupported;
    }
}

} // namespace vmxdeck::mixer_model
