/**
 * @file VmxDeckCore.h
 * @brief `VmxDeck::Bridge::VmxDeckCore`: `vmxdeck::app_core::AppCore` for .NET.
 */
#pragma once

/* ==== Application Includes ================================================ */
#include "VmxDeckTypes.h"

/* ==== Library Includes ==================================================== */
#include <vmxdeck/app_core/AppCore.h>

namespace VmxDeck::Bridge
{

/**
 * @brief One `vmxdeck::app_core::AppCore` for the Windows app, in .NET types.
 *
 * It owns the core: disposing it (or, failing that, finalizing it) clears
 * the wake handler, stops the core and frees it. `Wake` is raised on a
 * background thread when mixer or client changes are queued; the app then
 * hops to its UI thread and calls `TakeMixerChanges()` /
 * `TakeClientChanges()` and re-reads the snapshots. Peaks are polled with
 * `TakePeaks()`. Nothing throws.
 */
public ref class VmxDeckCore sealed
{
  public:
    /**
     * @brief A core on the system mixer, or on the synthetic mock mixer
     *        when @p mockMixer is set; null (see `LastCreateError`) if the
     *        mixer cannot be created.
     * @param appVolumesFile Where each app's volume is remembered; empty:
     *        not remembered. Windows remembers app volumes itself, so the
     *        mixer accepts it but needs nothing from it.
     */
    static VmxDeckCore ^Create(bool mockMixer, System::String ^appVolumesFile);

    /** @brief Why the last `Create()` returned null. */
    static property System::String ^LastCreateError {
        System::String ^get();
    }

    ~VmxDeckCore();
    !VmxDeckCore();

    // ---- Lifecycle ----

    /** @brief Starts the mixer and the client sources in @p settings;
     *         false if a source failed (see `LastError`). */
    bool Start(Settings ^settings);

    /** @brief Stops the client sources and the mixer. */
    void Stop();

    /** @brief Applies new settings, restarting only the sources that
     *         changed; false if a source failed. */
    bool ApplySettings(Settings ^settings);

    /** @brief True between `Start()` and `Stop()`. */
    property bool IsRunning
    {
        bool get();
    }

    /** @brief The settings last applied. */
    property Settings ^CurrentSettings {
        Settings ^get();
    }

    /** @brief The last failure, for showing to the user; empty if none. */
    property System::String ^LastError {
        System::String ^get();
    }

    /** @brief Raised on a background thread when changes are queued. */
    event System::EventHandler ^Wake;

    // ---- Mixer ----

    /** @brief Every device and session. */
    MixerSnapshot ^GetMixerSnapshot();

    /** @brief Drains the queued mixer events; true if there were any. */
    bool TakeMixerChanges();

    /** @brief The latest peak per device and session since the last call. */
    System::Collections::Generic::List<Peak ^> ^TakePeaks();

    /** @brief Peak sampling for the UI; 0 stops it (flyout closed). */
    void SetPeakPeriodMs(unsigned int periodMs);

    CommandStatus SetDeviceVolume(System::String ^deviceId, float volume);
    CommandStatus SetDeviceMute(System::String ^deviceId, bool muted);
    CommandStatus SetSessionVolume(
        System::String ^deviceId,
        System::String ^sessionId,
        float            volume
    );
    CommandStatus SetSessionMute(
        System::String ^deviceId,
        System::String ^sessionId,
        bool             muted
    );

    // ---- Clients ----

    /** @brief The client sources and connected clients. */
    ClientSnapshot ^GetClientSnapshot();

    /** @brief Drains the queued client events; true if there were any. */
    bool TakeClientChanges();

    // ---- Pairing ----

    /** @brief Makes a new pairing code, replacing any active one; null if
     *         none could be made. */
    PairingOffer ^BeginPairing();

    /** @brief Withdraws the active pairing code. */
    void CancelPairing();

    /** @brief The paired network clients, most recently paired first. */
    System::Collections::Generic::List<PairedClient ^> ^GetPairedClients();

    /** @brief Forgets paired client @p id and disconnects it; false if
     *         there is no such client. */
    bool RevokePairedClient(System::String ^id);

    /** @brief Pairs client @p clientId, which asked to be approved without
     *         a code, under the name it gave; false if it has not asked. */
    bool ApproveClient(unsigned long long clientId);

    // ---- Deck firmware ----

    /** @brief Loads every valid firmware package (`*.embr`) in @p dirPath,
     *         indexed by `boardId` (`AppCore::setFirmwareDirectory`). */
    bool SetFirmwareDirectory(System::String ^dirPath);

    /** @brief Sets the firmware package (.embr) offered to decks running
     *         older firmware; false if it can't be read. */
    bool SetFirmwarePackage(System::String ^path);

    /** @brief That package's version ("0.5.0"); empty with none. */
    property System::String ^BundledFirmwareVersion {
        System::String ^get();
    }

    /** @brief Installs the package on deck @p clientId in the background;
     *         false if it couldn't start. Watch `ClientSnapshot::FirmwareUpdate`. */
    bool UpdateFirmware(unsigned long long clientId);

    /** @brief The bundled package's details; null with none. */
    property FirmwarePackageInfo ^BundledFirmware {
        FirmwarePackageInfo ^get();
    }

    /** @brief The bundled package's details for @p boardId; null if none
     *         matches (`AppCore::bundledFirmwareForBoard`). */
    FirmwarePackageInfo ^BundledFirmwareForBoard(unsigned int boardId);

    /** @brief Reads the package at @p path; null if it isn't one. */
    static FirmwarePackageInfo ^InspectFirmwarePackage(System::String ^path);

    /** @brief Installs the package at @p path (a downloaded release) on deck
     *         @p clientId; false if it isn't for the deck's board or couldn't
     *         start (`AppCore::installFirmware`). */
    bool InstallFirmware(unsigned long long clientId, System::String ^path);

    /** @brief Parses a GitHub "list releases" JSON response for deck firmware
     *         packages (`AppCore::parseGitHubFirmwareReleases`). */
    static FirmwareReleaseListResult ^
    ParseGitHubFirmwareReleases(System::String ^releasesJson);

    /** @brief Verifies downloaded package bytes against `SHA256SUMS`
     *         (`AppCore::verifyFirmwareDownload`). */
    static FirmwareChecksumStatus VerifyFirmwareDownload(
        System::String ^assetName,
        System::String ^sumsText,
        array<unsigned char> ^payload
    );

  internal:
    /** @brief Raises `Wake`; called by the native wake handler. */
    void RaiseWake();

  private:
    explicit VmxDeckCore(vmxdeck::app_core::AppCore *pCore);

    vmxdeck::app_core::AppCore *m_pCore; /**< Owned; null once disposed. */
    System::IntPtr m_self; /**< Weak GCHandle to this, the wake context. */
};

} // namespace VmxDeck::Bridge
