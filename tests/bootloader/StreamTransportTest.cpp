/**
 * @file StreamTransportTest.cpp
 * @brief H-16: the real StreamTransport over TCP to the simulated device,
 *        the path the fwtool takes to Renode.
 */

/* ==== Application Includes ================================================ */
#include "sim/SimHelpers.h"
#include "sim/TcpSimServer.h"

/* ==== Library Includes ==================================================== */
#include <vmxdeck/firmware_update/StreamTransport.h>

/* ==== Standard Library Includes =========================================== */
#include <gtest/gtest.h>

using namespace vmxdeck::bltest;

TEST(
    StreamTransport,
    H16_UpdateOverTcp
)
{
    SimDevice device(deviceOptions());
    device.powerOn();
    const TcpSimServer server(device);

    auto transport = fu::StreamTransport::open(
        "tcp:127.0.0.1:" + std::to_string(server.port())
    );
    fu::BootloaderClient client(*transport);
    const auto           info = client.getInfo();
    ASSERT_TRUE(info.ok());
    EXPECT_EQ(info.value.prefix.boardId, VMXDECK_BL_BOARD_ID);

    fu::UpdaterOptions options;
    options.bReboot = false;
    fu::Updater updater(client, options);
    const auto  result =
        updater.run(makePackage(AppKind::Good, 0x02000000, testKey(), 20000));
    ASSERT_TRUE(result.ok()) << result.message;
    EXPECT_EQ(client.getInfo().value.prefix.appVersion, 0x02000000U);
}

TEST(
    StreamTransport,
    H17_ReadTimesOutAndRefusedPortThrows
)
{
    SimDevice device(deviceOptions());
    device.powerOn();
    const TcpSimServer server(device);
    auto               transport = fu::StreamTransport::open(
        "tcp:127.0.0.1:" + std::to_string(server.port())
    );
    std::array<uint8_t, 16> buffer{};
    EXPECT_EQ(transport->read(buffer, std::chrono::milliseconds(50)), 0U);
    EXPECT_THROW(
        (void)fu::StreamTransport::open("tcp:127.0.0.1:1"), fu::TransportClosed
    );
    EXPECT_THROW(
        (void)fu::StreamTransport::open("tcp:nonsense"), fu::TransportClosed
    );
}
