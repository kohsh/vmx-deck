/**
 * @file AppVolumeMemoryTest.cpp
 * @brief Unit tests for `vmxdeck::volume_memory::AppVolumeMemory`, on a fake
 *        vmx mixer.
 */

/* ==== Application Includes ================================================ */
#include "FakeVmx.h"

/* ==== Library Includes ==================================================== */
#include <gtest/gtest.h>
#include <vmxdeck/mixer_host/MixerHost.h>
#include <vmxdeck/volume_memory/AppVolumeMemory.h>

/* ==== Standard Library Includes =========================================== */
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <sstream>
#include <string>
#include <thread>

namespace
{

using namespace std::chrono_literals;
using vmxdeck::mixer_host::MixerHost;
using vmxdeck::testing::FakeAudioDevice;
using vmxdeck::testing::FakeAudioSession;
using vmxdeck::testing::FakeVolumeMixer;
using vmxdeck::volume_memory::AppVolumeMemory;
using Capability = vmx::AudioSession::ControlCapability;

constexpr auto kMusicPath = "/Applications/Music.app";

/* ==== Internal Types ====================================================== */

/** @brief A file path, named after the running test, removed at the end. */
struct TempFile
{
    std::filesystem::path path;

    TempFile()
    : path(
          std::filesystem::temp_directory_path() /
          (std::string("vmxdeck-app-volume-memory-") +
           ::testing::UnitTest::GetInstance()->current_test_info()->name() +
           ".txt")
      )
    {
        std::filesystem::remove(path);
    }
    ~TempFile()
    {
        std::error_code ec;
        std::filesystem::remove(path, ec);
    }
    TempFile(const TempFile &)            = delete;
    TempFile &operator=(const TempFile &) = delete;
    TempFile(TempFile &&)                 = delete;
    TempFile &operator=(TempFile &&)      = delete;

    [[nodiscard]] std::string read() const
    {
        const std::ifstream in(path, std::ios::binary);
        std::ostringstream  text;
        text << in.rdbuf();
        return text.str();
    }

    void write(
        const std::string &text
    ) const
    {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out << text;
    }
};

/** @brief A fake mixer with one device and no sessions yet. */
struct Fixture
{
    std::shared_ptr<FakeVolumeMixer> pMixer =
        std::make_shared<FakeVolumeMixer>();
    std::shared_ptr<FakeAudioDevice> pSpeakers =
        std::make_shared<FakeAudioDevice>("Speakers", true, 0.5F, false);
    std::shared_ptr<MixerHost> pHost;

    Fixture()
    {
        pMixer->addFakeDevice("d1", pSpeakers);
        pHost = std::make_shared<MixerHost>(pMixer);
    }

    /** @brief A Music session at @p volume, added to the speakers as @p id. */
    [[nodiscard]] std::shared_ptr<FakeAudioSession> addMusic(
        const std::string &id,
        float              volume,
        Capability         capability = Capability::Full
    ) const
    {
        auto pSession = std::make_shared<FakeAudioSession>(
            "Music", 1234U, volume, false, capability
        );
        pSession->emitIconPath(kMusicPath);
        pSpeakers->addFakeSession(id, pSession);
        return pSession;
    }
};

/* ==== Forward Declarations ================================================ */

bool        waitFor(const std::function<bool()> &condition);
bool        near(float a, float b);
std::string musicLine(int units);

/* ==== Static Function Implementations ===================================== */

/** @brief Polls @p condition until it holds (true) or 2 s pass (false). */
bool
waitFor
(
    const std::function<bool()> &condition
)
{
    const auto deadline = std::chrono::steady_clock::now() + 2s;
    while (std::chrono::steady_clock::now() < deadline)
    {
        if (condition())
        {
            return true;
        }
        std::this_thread::sleep_for(2ms);
    }
    return condition();
}

/**
 * @brief A volume file remembering Music at @p units ten-thousandths. Tests
 *        wait for that restore to know the memory has seen the session.
 */
std::string
musicLine
(
    int units
)
{
    return "vmxdeck-app-volumes 1\n" + std::to_string(units) +
           "\ticon:" + kMusicPath + "\n";
}

/** @brief True if two volumes are the same to the file's precision. */
bool
near
(
    float a,
    float b
)
{
    return std::fabs(a - b) < 0.0002F;
}

/* ==== Tests =============================================================== */

TEST(
    AppVolumeMemoryTest,
    NeedsAMixerHost
)
{
    EXPECT_THROW(AppVolumeMemory(nullptr), std::invalid_argument);
}

TEST(
    AppVolumeMemoryTest,
    RestoresTheRememberedVolumeWhenTheAppAppears
)
{
    const TempFile file;
    file.write(
        std::string("vmxdeck-app-volumes 1\n3000\ticon:") + kMusicPath + "\n"
    );
    const Fixture   fx;
    AppVolumeMemory memory(fx.pHost);
    memory.start(file.path);
    EXPECT_TRUE(memory.isRunning());
    EXPECT_EQ(memory.file(), file.path);

    const auto pMusic = fx.addMusic("s1", 1.0F);
    EXPECT_TRUE(waitFor([&] { return near(pMusic->getVolume(), 0.3F); }));
}

TEST(
    AppVolumeMemoryTest,
    RestoresAppsAlreadyPlayingWhenItStarts
)
{
    const TempFile file;
    file.write(
        std::string("vmxdeck-app-volumes 1\n3000\ticon:") + kMusicPath + "\n"
    );
    const Fixture fx;
    const auto    pMusic = fx.addMusic("s1", 1.0F);

    AppVolumeMemory memory(fx.pHost);
    memory.start(file.path);
    EXPECT_TRUE(waitFor([&] { return near(pMusic->getVolume(), 0.3F); }));
}

TEST(
    AppVolumeMemoryTest,
    RemembersChangesAndWritesThemSoonAfter
)
{
    const TempFile file;
    file.write(musicLine(9000));
    const Fixture   fx;
    const auto      pMusic = fx.addMusic("s1", 1.0F);
    AppVolumeMemory memory(fx.pHost);
    memory.start(file.path, 20ms);
    ASSERT_TRUE(waitFor([&] { return near(pMusic->getVolume(), 0.9F); }));

    pMusic->emitVolume(0.6F); // A change from anywhere: deck, web, OS.
    EXPECT_TRUE(waitFor([&] { return file.read() == musicLine(6000); }));
    EXPECT_EQ(memory.lastError(), "");
}

TEST(
    AppVolumeMemoryTest,
    StoppingWritesChangesNotYetSaved
)
{
    const std::string kSounds = "8000\tsystem-sounds\n";
    const TempFile    file;
    file.write(musicLine(9000) + kSounds);
    const Fixture fx;
    const auto    pMusic = fx.addMusic("s1", 1.0F);
    {
        AppVolumeMemory memory(fx.pHost);
        memory.start(file.path, 1h);
        ASSERT_TRUE(waitFor([&] { return near(pMusic->getVolume(), 0.9F); }));
        pMusic->emitVolume(0.4F);

        // vmx delivers changes in order on its own thread: once System
        // Sounds is restored, the memory has seen Music's change too.
        const auto pSounds = std::make_shared<FakeAudioSession>(
            "System Sounds", 99U, 1.0F, false, Capability::Full
        );
        pSounds->emitSystemSounds(true);
        fx.pSpeakers->addFakeSession("s2", pSounds);
        ASSERT_TRUE(waitFor([&] { return near(pSounds->getVolume(), 0.8F); }));

        memory.stop(); // Writes the change not yet saved.
        EXPECT_FALSE(memory.isRunning());
        memory.stop(); // Idempotent.
    }
    EXPECT_EQ(
        file.read(), "vmxdeck-app-volumes 1\n" + kSounds +
                         "4000\ticon:" + std::string(kMusicPath) + "\n"
    );
}

TEST(
    AppVolumeMemoryTest,
    AnAppThatPlaysAgainGetsItsLastVolume
)
{
    const TempFile file;
    file.write(musicLine(9000));
    const Fixture   fx;
    AppVolumeMemory memory(fx.pHost);
    memory.start(file.path, 1ms);

    const auto pFirst = fx.addMusic("s1", 1.0F);
    ASSERT_TRUE(waitFor([&] { return near(pFirst->getVolume(), 0.9F); }));
    pFirst->emitVolume(0.35F);
    ASSERT_TRUE(waitFor([&] { return file.read() == musicLine(3500); }));
    fx.pSpeakers->removeFakeSession("s1");

    const auto pSecond = fx.addMusic("s2", 1.0F); // The app relaunched.
    EXPECT_TRUE(waitFor([&] { return near(pSecond->getVolume(), 0.35F); }));
}

TEST(
    AppVolumeMemoryTest,
    WaitsForFullControlBeforeRestoringOrRemembering
)
{
    const TempFile file;
    file.write(
        std::string("vmxdeck-app-volumes 1\n4000\ticon:") + kMusicPath + "\n"
    );
    const Fixture   fx;
    AppVolumeMemory memory(fx.pHost);
    memory.start(file.path, 10ms);

    const auto pMusic =
        fx.addMusic("s1", 1.0F, Capability::PendingAuthorization);
    std::this_thread::sleep_for(50ms);
    EXPECT_TRUE(near(pMusic->getVolume(), 1.0F)); // Can't set it yet.
    pMusic->emitVolume(0.9F);                     // Not remembered either.
    std::this_thread::sleep_for(50ms);

    pMusic->emitControlCapability(Capability::Full); // Recording allowed.
    EXPECT_TRUE(waitFor([&] { return near(pMusic->getVolume(), 0.4F); }));
    memory.stop();
    EXPECT_NE(file.read().find("4000\t"), std::string::npos);
}

TEST(
    AppVolumeMemoryTest,
    RemembersAChangeMadeAfterARestore
)
{
    const TempFile file;
    file.write(
        std::string("vmxdeck-app-volumes 1\n3000\ticon:") + kMusicPath + "\n"
    );
    const Fixture   fx;
    AppVolumeMemory memory(fx.pHost);
    memory.start(file.path, 10ms);
    const auto pMusic = fx.addMusic("s1", 1.0F);
    ASSERT_TRUE(waitFor([&] { return near(pMusic->getVolume(), 0.3F); }));
    std::this_thread::sleep_for(50ms); // The restore's own update arrives.

    pMusic->emitVolume(0.8F);
    std::this_thread::sleep_for(50ms);
    memory.stop();
    EXPECT_NE(file.read().find("8000\t"), std::string::npos);
}

TEST(
    AppVolumeMemoryTest,
    LeavesSessionsItCantControlAlone
)
{
    const TempFile file;
    file.write("vmxdeck-app-volumes 1\n3000\tname:Restricted\n");
    const Fixture fx;
    const auto    pRestricted = std::make_shared<FakeAudioSession>(
        "Restricted", 5555U, 1.0F, false, Capability::Unsupported
    );
    fx.pSpeakers->addFakeSession("s1", pRestricted);
    AppVolumeMemory memory(fx.pHost);
    memory.start(file.path);
    std::this_thread::sleep_for(100ms);
    EXPECT_TRUE(near(pRestricted->getVolume(), 1.0F));
}

TEST(
    AppVolumeMemoryTest,
    MuteIsNotRemembered
)
{
    const TempFile  file;
    const Fixture   fx;
    const auto      pMusic = fx.addMusic("s1", 0.5F);
    AppVolumeMemory memory(fx.pHost);
    memory.start(file.path, 10ms);
    std::this_thread::sleep_for(50ms);
    pMusic->emitMute(true);
    std::this_thread::sleep_for(50ms);
    memory.stop();
    EXPECT_FALSE(std::filesystem::exists(file.path));
}

TEST(
    AppVolumeMemoryTest,
    ReportsAFileItCantReadAndStillRuns
)
{
    const TempFile file;
    file.write("not ours\n");
    const Fixture   fx;
    AppVolumeMemory memory(fx.pHost);
    memory.start(file.path);
    EXPECT_TRUE(memory.isRunning());
    EXPECT_NE(memory.lastError(), "");
}

} // namespace
