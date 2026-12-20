#include "joiner.h"

#include <cassert>
#include <cstdio>
#include <vector>

#include <gtest/gtest.h>

#include "joiner.h"

int f1(int x, double y) {
    return x + static_cast<int>(y);
}

bool f2(const std::string& s) {
    return !s.empty();
}

using F1 = int (*)(int, double);
using F2 = bool (*)(const std::string&);

class InterfaceBase {
public:
    virtual ~InterfaceBase() = default;
};

class InterfaceDerived final : public InterfaceBase {};

TEST(JoinerTest, joiner_test) {
    Joiner joiner;

    printf("[JT] register functions\n");
    ASSERT_TRUE(joiner.Set("I1", &f1));
    ASSERT_TRUE(joiner.Set("I2", &f2));

    // I1: отримання за типом функції
    auto p1 = joiner.Get<decltype(&f1)>("I1");
    ASSERT_NE(p1, nullptr);
    ASSERT_EQ(p1, &f1);
    ASSERT_EQ(p1(10, 2.5), 12);

    // I1: отримання за іменованим типом
    auto p1_alias = joiner.Get<F1>("I1");
    ASSERT_NE(p1_alias, nullptr);
    ASSERT_EQ(p1_alias, &f1);

    // I2: правильна сигнатура
    auto p2 = joiner.Get<decltype(&f2)>("I2");
    ASSERT_NE(p2, nullptr);
    ASSERT_EQ(p2, &f2);
    ASSERT_TRUE(p2("hello"));

    // I1: неправильна сигнатура
    ASSERT_EQ(joiner.Get<decltype(&f2)>("I1"), nullptr);

    // I1: неправильна сигнатура через alias
    ASSERT_EQ(joiner.Get<F2>("I1"), nullptr);

    // I3: неіснуючий ключ
    ASSERT_EQ(joiner.Get<F1>("I3"), nullptr);

    const auto allF1 = joiner.GetAll<F1>();
    ASSERT_EQ(allF1.size(), 1U);
    ASSERT_EQ(allF1.front(), &f1);

    const auto allF2 = joiner.GetAll<F2>();
    ASSERT_EQ(allF2.size(), 1U);
    ASSERT_EQ(allF2.front(), &f2);

    InterfaceDerived interface;
    ASSERT_TRUE(joiner.Set<InterfaceBase>("I3", &interface));
    ASSERT_EQ(joiner.Get<InterfaceDerived*>("I3"), &interface);
    ASSERT_EQ(joiner.Get<InterfaceBase*>("I3"), &interface);

    const auto allBase = joiner.GetAll<InterfaceBase*>();
    ASSERT_EQ(allBase.size(), 1U);
    ASSERT_EQ(allBase.front(), &interface);
}

TEST(JoinerTest, rejects_duplicate_empty_and_null) {
    Joiner joiner;
    InterfaceDerived first;
    InterfaceDerived second;

    printf("[JR] register the first interface\n");
    ASSERT_TRUE(joiner.Set<InterfaceBase>("I", &first));

    printf("[JR] reject the duplicate key, the empty key and the null interface\n");
    ASSERT_FALSE(joiner.Set<InterfaceBase>("I", &second));
    ASSERT_FALSE(joiner.Set<InterfaceBase>("", &second));
    ASSERT_FALSE(joiner.Set<InterfaceBase>("J", static_cast<InterfaceDerived*>(nullptr)));
    ASSERT_EQ(joiner.Get<InterfaceDerived*>("I"), &first);
    ASSERT_EQ(joiner.Get<InterfaceBase*>("J"), nullptr);

    printf("[JR] clear and register the key again\n");
    joiner.Clear();
    ASSERT_EQ(joiner.Get<InterfaceBase*>("I"), nullptr);
    ASSERT_TRUE(joiner.Set<InterfaceBase>("I", &second));
    ASSERT_EQ(joiner.Get<InterfaceDerived*>("I"), &second);
}

TEST(JoinerTest, keeps_registration_order) {
    Joiner joiner;
    const std::vector<InterfaceKey> keys{"Z", "A", "M", "B", "Y", "C"};
    std::vector<InterfaceDerived> interfaces(keys.size());

    printf("[JO] register %zu interfaces in a non-alphabetical order\n", keys.size());
    for (size_t index = 0; index < keys.size(); ++index) {
        ASSERT_TRUE(joiner.Set<InterfaceBase>(keys[index], &interfaces[index]));
    }

    printf("[JO] check GetAll and GetAllNamed order\n");
    const auto all = joiner.GetAll<InterfaceBase*>();
    const auto named = joiner.GetAllNamed<InterfaceBase*>();
    ASSERT_EQ(all.size(), keys.size());
    ASSERT_EQ(named.size(), keys.size());
    for (size_t index = 0; index < keys.size(); ++index) {
        ASSERT_EQ(all[index], &interfaces[index]);
        ASSERT_EQ(named[index].first, keys[index]);
        ASSERT_EQ(named[index].second, &interfaces[index]);
    }
}
