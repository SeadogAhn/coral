#include "test_framework.h"
#include "coral.h"

CORAL_TEST(core_types, result_and_scope_guards) {
    auto ok_res = coral::result<int>::ok(21);
    CORAL_EXPECT_TRUE(ok_res.is_ok());
    auto doubled = ok_res.map([](const int& v) { return v * 2; });
    CORAL_EXPECT_EQ(doubled.value(), 42);

    coral::result<int> err_res = coral::make_error("invalid input", 400);
    CORAL_EXPECT_TRUE(err_res.is_err());
    CORAL_EXPECT_EQ(err_res.value_or(99), 99);
    CORAL_EXPECT_EQ(err_res.error().code, 400);

    int exit_cnt = 0;
    int fail_cnt = 0;
    int succ_cnt = 0;
    {
        CORAL_DEFER(++exit_cnt);
        auto sf = coral::make_scope_fail([&]() { ++fail_cnt; });
        auto ss = coral::make_scope_success([&]() { ++succ_cnt; });
    }
    CORAL_EXPECT_EQ(exit_cnt, 1);
    CORAL_EXPECT_EQ(fail_cnt, 0);
    CORAL_EXPECT_EQ(succ_cnt, 1);

    try {
        auto sf = coral::make_scope_fail([&]() { ++fail_cnt; });
        auto ss = coral::make_scope_success([&]() { ++succ_cnt; });
        throw std::runtime_error("boom");
    } catch (...) {
    }
    CORAL_EXPECT_EQ(fail_cnt, 1);
    CORAL_EXPECT_EQ(succ_cnt, 1);
}

CORAL_TEST(core_types, geometry_and_contiguous_matrices) {
    coral::rect<int> r(10, 20, 30, 40);
    const auto ul = r.ul();
    CORAL_EXPECT_EQ(ul.x, 10);
    CORAL_EXPECT_EQ(ul.y, 20);
    CORAL_EXPECT_EQ(r.area(), 1200);
    CORAL_EXPECT_TRUE(r.contains(coral::point<int>(25, 50)));

    coral::mat_bool empty_bool(0, 0);
    CORAL_EXPECT_TRUE(empty_bool.empty());
    coral::mat_bool bmat(true, 2, 3);
    bmat[1][2] = false;
    CORAL_EXPECT_TRUE(bmat[0][0]);
    CORAL_EXPECT_FALSE(bmat[1][2]);

    const int vals_a[6] = {1, 2, 3, 4, 5, 6};
    const int vals_b[6] = {7, 8, 9, 10, 11, 12};
    coral::mat_2d<int> mat_a(vals_a, 2, 3);
    coral::mat_2d<int> mat_b(vals_b, 3, 2);
    auto mat_c = mat_a * mat_b;
    CORAL_EXPECT_EQ(mat_c.row_size(), 2u);
    CORAL_EXPECT_EQ(mat_c.col_size(), 2u);
    CORAL_EXPECT_EQ(mat_c[0][0], 58);
    CORAL_EXPECT_EQ(mat_c[0][1], 64);
    CORAL_EXPECT_EQ(mat_c[1][0], 139);
    CORAL_EXPECT_EQ(mat_c[1][1], 154);

    mat_a.rotate(coral::rotate_angle::cw_90);
    CORAL_EXPECT_EQ(mat_a.row_size(), 3u);
    CORAL_EXPECT_EQ(mat_a.col_size(), 2u);
    CORAL_EXPECT_EQ(mat_a[0][0], 4);
    CORAL_EXPECT_EQ(mat_a[0][1], 1);
    CORAL_EXPECT_EQ(mat_a[2][0], 6);
    CORAL_EXPECT_EQ(mat_a[2][1], 3);

    coral::mat_3d<double> m3(2, 3, 4);
    m3[1][2][3] = 9.75;
    CORAL_EXPECT_NEAR(m3.at(1, 2, 3), 9.75, 1e-9);
}

CORAL_TEST(core_types, byte_buffer_and_net_msg_serialization) {
    coral::net_msg_t msg;
    msg.cmd = 777;
    msg.set("flag", true);
    msg.set("i32", -123456);
    msg.set("i64", static_cast<long long>(9876543210123LL));
    msg.set("flt", 3.14159f);
    msg.set("dbl", 2.718281828459045);
    msg.set("text", std::string("안녕하세요 Coral!"));
    msg.set("blob", std::vector<uint8_t>{0xDE, 0xAD, 0xBE, 0xEF});

    coral::byte_buffer buf = msg.serialize();
    CORAL_EXPECT_FALSE(buf.empty());

    coral::net_msg_t decoded;
    decoded.deserialize(buf);
    CORAL_EXPECT_EQ(decoded.cmd, 777);
    CORAL_EXPECT_EQ(decoded.get<bool>("flag"), true);
    CORAL_EXPECT_EQ(decoded.get<int>("i32"), -123456);
    CORAL_EXPECT_EQ(decoded.get<long long>("i64"), 9876543210123LL);
    CORAL_EXPECT_NEAR(decoded.get<float>("flt"), 3.14159f, 1e-5f);
    CORAL_EXPECT_NEAR(decoded.get<double>("dbl"), 2.718281828459045, 1e-12);
    CORAL_EXPECT_EQ(decoded.get<std::string>("text"), "안녕하세요 Coral!");
    CORAL_EXPECT_EQ(decoded.get<std::vector<uint8_t>>("blob").size(), 4u);
}
