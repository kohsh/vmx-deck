/**
 * @file WebOriginPolicyTest.cpp
 * @brief Unit tests for `vmxdeck::web_service::WebOriginPolicy`.
 */

/* ==== Library Includes ==================================================== */
#include <gtest/gtest.h>
#include <vmxdeck/web_service/WebOriginPolicy.h>

using vmxdeck::web_service::WebOriginPolicy;

/* ==== Tests =============================================================== */

TEST(
    WebOriginPolicyTest,
    AllowsLocalHostNames
)
{
    EXPECT_TRUE(WebOriginPolicy::isAllowedHost("192.168.1.20:8080"));
    EXPECT_TRUE(WebOriginPolicy::isAllowedHost("127.0.0.1"));
    EXPECT_TRUE(WebOriginPolicy::isAllowedHost("[::1]:8080"));
    EXPECT_TRUE(WebOriginPolicy::isAllowedHost("localhost:8080"));
    EXPECT_TRUE(WebOriginPolicy::isAllowedHost("studio-mac.local:8080"));
    EXPECT_TRUE(WebOriginPolicy::isAllowedHost("STUDIO-PC:8080"));
}

TEST(
    WebOriginPolicyTest,
    RefusesPublicNamesSoDnsRebindingFails
)
{
    EXPECT_FALSE(WebOriginPolicy::isAllowedHost(""));
    EXPECT_FALSE(WebOriginPolicy::isAllowedHost("evil.example.com"));
    EXPECT_FALSE(WebOriginPolicy::isAllowedHost("evil.example.com:8080"));
    EXPECT_FALSE(WebOriginPolicy::isAllowedHost("[::1].evil.example.com"));
    EXPECT_FALSE(WebOriginPolicy::isAllowedHost("bad host:80"));
}

TEST(
    WebOriginPolicyTest,
    OriginMustMatchHost
)
{
    EXPECT_TRUE(WebOriginPolicy::isAllowedUpgrade("10.0.0.5:8080", ""));
    EXPECT_TRUE(
        WebOriginPolicy::isAllowedUpgrade(
            "10.0.0.5:8080", "http://10.0.0.5:8080"
        )
    );
    EXPECT_FALSE(
        WebOriginPolicy::isAllowedUpgrade(
            "10.0.0.5:8080", "http://evil.example.com"
        )
    );
    EXPECT_FALSE(
        WebOriginPolicy::isAllowedUpgrade(
            "10.0.0.5:8080", "http://10.0.0.5:9090"
        )
    );
    EXPECT_FALSE(WebOriginPolicy::isAllowedUpgrade("10.0.0.5:8080", "null"));
    EXPECT_FALSE(
        WebOriginPolicy::isAllowedUpgrade(
            "evil.example.com", "http://evil.example.com"
        )
    );
}
