/**
 * @file tests/unit/test_nvhttp_serverinfo.cpp
 * @brief Regression tests for the `/serverinfo` paired-client fields.
 */

// test includes
#include "../tests_common.h"

// standard includes
#include <memory>
#include <string>

// lib includes
#include <boost/property_tree/ptree.hpp>

// local includes
#include <src/config.h>
#include <src/crypto.h>
#include <src/nvhttp.h>

TEST(NvhttpServerinfoTest, MissingCertificateFailsClosedWithoutDereferencing) {
  boost::property_tree::ptree tree;

  EXPECT_FALSE(nvhttp::test_support::apply_serverinfo_fields_for_test(tree, nullptr));
  EXPECT_TRUE(tree.empty());
}

TEST(NvhttpServerinfoTest, PairedCertificateAddsPermissionAndCommands) {
  auto cert = std::make_shared<crypto::named_cert_t>();
  cert->name = "serverinfo-test";
  cert->perm = crypto::PERM::server_cmd;

  auto saved_commands = std::move(config::sunshine.server_cmds);
  config::sunshine.server_cmds.emplace_back(
    std::string {"Reboot"},
    std::string {"shutdown /r"},
    true
  );

  boost::property_tree::ptree tree;
  EXPECT_TRUE(nvhttp::test_support::apply_serverinfo_fields_for_test(tree, cert));
  EXPECT_EQ(
    tree.get<std::string>("root.Permission"),
    std::to_string(static_cast<std::uint32_t>(crypto::PERM::server_cmd))
  );
  EXPECT_EQ(tree.get_child("root").count("ServerCommand"), 1U);

  config::sunshine.server_cmds = std::move(saved_commands);
}
