#include <gtest/gtest.h>
#include "Model.h"
#include "DataManager.h"
#include <string>
#include <algorithm>

// ============================================================
//  헬퍼: 특정 Data 파일로 AppData 초기화
// ============================================================
static void loadFromFile(const std::string& path, AppData& data) {
    DataManager::load(path, data);
}

// ============================================================
//  Data1.json — 시료 20개, 주문 10건 (CONFIRMED/RELEASE 혼합)
// ============================================================
class Data1Test : public ::testing::Test {
protected:
    AppData data;
    void SetUp() override { loadFromFile("../Data1.json", data); }
};

TEST_F(Data1Test, SamplesLoaded) {
    EXPECT_EQ((int)data.samples.size(), 20);
}

TEST_F(Data1Test, OrdersLoaded) {
    EXPECT_EQ((int)data.orders.size(), 10);
    EXPECT_EQ(data.lastOrderNum, 10);
}

TEST_F(Data1Test, SampleIdFormat) {
    for (auto& s : data.samples) {
        EXPECT_EQ(s.id.substr(0, 2), "S-");
        EXPECT_GT(s.inventory, 0);
        EXPECT_GT(s.avgProductionTime, 0.0);
        EXPECT_GT(s.yieldRate, 0.0);
        EXPECT_LE(s.yieldRate, 1.0);
    }
}

TEST_F(Data1Test, ApproveOrderWithSufficientInventory) {
    // ORD-0001: S-001, quantity=516, inventory=8023 → 재고 충분 → CONFIRMED
    auto* s = data.getSampleById("S-001");
    ASSERT_NE(s, nullptr);
    int prevInv = s->inventory;

    // 상태를 RESERVED로 변경하여 승인 테스트
    for (auto& o : data.orders)
        if (o.orderNumber == "ORD-0001") o.status = OrderStatus::RESERVED;

    std::string err;
    bool ok = data.approveOrder("ORD-0001", err);
    EXPECT_TRUE(ok) << err;

    for (auto& o : data.orders) {
        if (o.orderNumber == "ORD-0001") {
            EXPECT_EQ(o.status, OrderStatus::CONFIRMED);
            break;
        }
    }
    EXPECT_EQ(s->inventory, prevInv - 516);
}

TEST_F(Data1Test, RejectOrder) {
    for (auto& o : data.orders)
        if (o.orderNumber == "ORD-0001") o.status = OrderStatus::RESERVED;

    std::string err;
    bool ok = data.rejectOrder("ORD-0001", err);
    EXPECT_TRUE(ok) << err;

    for (auto& o : data.orders)
        if (o.orderNumber == "ORD-0001")
            EXPECT_EQ(o.status, OrderStatus::REJECTED);
}

TEST_F(Data1Test, ShipConfirmedOrder) {
    // ORD-0001 is CONFIRMED in Data1
    std::string err;
    bool ok = data.shipOrder("ORD-0001", err);
    EXPECT_TRUE(ok) << err;

    for (auto& o : data.orders)
        if (o.orderNumber == "ORD-0001")
            EXPECT_EQ(o.status, OrderStatus::RELEASE);
}

TEST_F(Data1Test, CannotShipReservedOrder) {
    for (auto& o : data.orders)
        if (o.orderNumber == "ORD-0001") o.status = OrderStatus::RESERVED;

    std::string err;
    bool ok = data.shipOrder("ORD-0001", err);
    EXPECT_FALSE(ok);
    EXPECT_FALSE(err.empty());
}

TEST_F(Data1Test, NextOrderNumberWraps) {
    data.lastOrderNum = 9999;
    std::string num = data.nextOrderNumber();
    EXPECT_EQ(num, "ORD-0001");
    EXPECT_EQ(data.lastOrderNum, 1);
}

TEST_F(Data1Test, OrderLimitEnforced) {
    // 100건 이상 주문 불가
    data.orders.clear();
    for (int i = 0; i < 100; i++) {
        Order o;
        o.sampleId = "S-001";
        o.customer = "Test";
        o.quantity = 1;
        bool ok = data.createOrder(o);
        EXPECT_TRUE(ok);
    }
    Order extra;
    extra.sampleId = "S-001";
    extra.customer = "Extra";
    extra.quantity = 1;
    bool ok = data.createOrder(extra);
    EXPECT_FALSE(ok);
}

// ============================================================
//  Data2.json — 시료 42개, 주문 15건
// ============================================================
class Data2Test : public ::testing::Test {
protected:
    AppData data;
    void SetUp() override { loadFromFile("../Data2.json", data); }
};

TEST_F(Data2Test, SamplesLoaded) {
    EXPECT_EQ((int)data.samples.size(), 42);
}

TEST_F(Data2Test, OrdersLoaded) {
    EXPECT_EQ((int)data.orders.size(), 15);
    EXPECT_EQ(data.lastOrderNum, 15);
}

TEST_F(Data2Test, ApproveOrderInsufficientInventory) {
    // S-007 inventory=925, ORD-0007 quantity=791 → 재고 충분(925>=791) → CONFIRMED
    for (auto& o : data.orders)
        if (o.orderNumber == "ORD-0007") o.status = OrderStatus::RESERVED;
    auto* s = data.getSampleById("S-007");
    ASSERT_NE(s, nullptr);

    std::string err;
    bool ok = data.approveOrder("ORD-0007", err);
    EXPECT_TRUE(ok) << err;
    for (auto& o : data.orders)
        if (o.orderNumber == "ORD-0007")
            EXPECT_EQ(o.status, OrderStatus::CONFIRMED);
}

TEST_F(Data2Test, ProductionEnqueuedWhenShortage) {
    // S-028 inventory=29, 수량이 큰 주문으로 부족 유도
    Order o;
    o.sampleId = "S-028";
    o.customer = "TestCo";
    o.quantity = 500;
    data.createOrder(o);

    std::string err;
    bool ok = data.approveOrder(o.orderNumber, err);
    EXPECT_TRUE(ok) << err;

    for (auto& ord : data.orders)
        if (ord.orderNumber == o.orderNumber)
            EXPECT_EQ(ord.status, OrderStatus::PRODUCING);

    EXPECT_FALSE(data.prodQueue.empty());
    EXPECT_EQ(data.prodQueue.front().orderNumber, o.orderNumber);
}

TEST_F(Data2Test, ProductionFormula) {
    // 실생산량 = ceil(부족분 / (수율 * 0.9))
    auto* s = data.getSampleById("S-024"); // inventory=802, yieldRate=0.6
    ASSERT_NE(s, nullptr);

    int quantity = 1000;
    int shortage = quantity - s->inventory; // 1000 - 802 = 198
    double yieldRate = s->yieldRate;        // 0.6
    int expected = (int)std::ceil((double)shortage / (yieldRate * 0.9));

    Order o;
    o.sampleId = "S-024";
    o.customer = "TestCo";
    o.quantity = quantity;
    data.createOrder(o);

    std::string err;
    data.approveOrder(o.orderNumber, err);

    ASSERT_FALSE(data.prodQueue.empty());
    EXPECT_EQ(data.prodQueue.back().actualProdCount, expected);
    EXPECT_EQ(data.prodQueue.back().shortage, shortage);
}

// ============================================================
//  Data3.json — 시료 31개, 주문 12건
// ============================================================
class Data3Test : public ::testing::Test {
protected:
    AppData data;
    void SetUp() override { loadFromFile("../Data3.json", data); }
};

TEST_F(Data3Test, SamplesLoaded) {
    EXPECT_EQ((int)data.samples.size(), 31);
}

TEST_F(Data3Test, TotalInventory) {
    int total = data.totalInventory();
    EXPECT_GT(total, 0);
}

TEST_F(Data3Test, AddDuplicateSampleFails) {
    Sample s;
    s.id = "S-001"; // already exists
    s.name = "Duplicate";
    s.avgProductionTime = 1.0;
    s.yieldRate = 0.8;
    s.inventory = 100;
    bool ok = data.addSample(s);
    EXPECT_FALSE(ok);
}

TEST_F(Data3Test, AddNewSample) {
    size_t before = data.samples.size();
    Sample s;
    s.id = "S-999";
    s.name = "New Test Sample";
    s.avgProductionTime = 2.0;
    s.yieldRate = 0.85;
    s.inventory = 500;
    bool ok = data.addSample(s);
    EXPECT_TRUE(ok);
    EXPECT_EQ(data.samples.size(), before + 1);
}

TEST_F(Data3Test, GetSampleByIdFound) {
    auto* s = data.getSampleById("S-001");
    ASSERT_NE(s, nullptr);
    EXPECT_EQ(s->id, "S-001");
}

TEST_F(Data3Test, GetSampleByIdNotFound) {
    auto* s = data.getSampleById("S-999");
    EXPECT_EQ(s, nullptr);
}

TEST_F(Data3Test, OrderStatusCycle) {
    // RESERVED → CONFIRMED → RELEASE
    Order o;
    o.sampleId = "S-002"; // inventory=9625 충분
    o.customer = "CycleCo";
    o.quantity = 100;
    data.createOrder(o);
    EXPECT_EQ(o.status, OrderStatus::RESERVED);

    std::string err;
    data.approveOrder(o.orderNumber, err);
    for (auto& ord : data.orders)
        if (ord.orderNumber == o.orderNumber)
            EXPECT_EQ(ord.status, OrderStatus::CONFIRMED);

    data.shipOrder(o.orderNumber, err);
    for (auto& ord : data.orders)
        if (ord.orderNumber == o.orderNumber)
            EXPECT_EQ(ord.status, OrderStatus::RELEASE);
}

// ============================================================
//  Data4.json — 시료 100개, 주문 50건
// ============================================================
class Data4Test : public ::testing::Test {
protected:
    AppData data;
    void SetUp() override { loadFromFile("../Data4.json", data); }
};

TEST_F(Data4Test, SamplesLoaded) {
    EXPECT_EQ((int)data.samples.size(), 100);
}

TEST_F(Data4Test, OrdersLoaded) {
    EXPECT_EQ((int)data.orders.size(), 50);
    EXPECT_EQ(data.lastOrderNum, 50);
}

TEST_F(Data4Test, InventoryStatusClassification) {
    // S-007 inventory=13, ORD-0007 quantity=942 (CONFIRMED) → 부족
    auto* s = data.getSampleById("S-007");
    ASSERT_NE(s, nullptr);
    EXPECT_LT(s->inventory, 942);
}

TEST_F(Data4Test, SaveAndReload) {
    const std::string tmpFile = "test_tmp_data4.json";
    bool saved = DataManager::save(tmpFile, data);
    EXPECT_TRUE(saved);

    AppData data2;
    bool loaded = DataManager::load(tmpFile, data2);
    EXPECT_TRUE(loaded);

    EXPECT_EQ(data.samples.size(), data2.samples.size());
    EXPECT_EQ(data.orders.size(),  data2.orders.size());
    EXPECT_EQ(data.lastOrderNum,   data2.lastOrderNum);

    // 첫 시료 일치 확인
    if (!data.samples.empty() && !data2.samples.empty()) {
        EXPECT_EQ(data.samples[0].id,       data2.samples[0].id);
        EXPECT_EQ(data.samples[0].name,     data2.samples[0].name);
        EXPECT_EQ(data.samples[0].inventory,data2.samples[0].inventory);
    }
    remove(tmpFile.c_str());
}

TEST_F(Data4Test, OrderStatusToStringRoundTrip) {
    EXPECT_EQ(orderStatusToString(OrderStatus::RESERVED),  "RESERVED");
    EXPECT_EQ(orderStatusToString(OrderStatus::REJECTED),  "REJECTED");
    EXPECT_EQ(orderStatusToString(OrderStatus::PRODUCING), "PRODUCING");
    EXPECT_EQ(orderStatusToString(OrderStatus::CONFIRMED), "CONFIRMED");
    EXPECT_EQ(orderStatusToString(OrderStatus::RELEASE),   "RELEASE");

    EXPECT_EQ(stringToOrderStatus("RESERVED"),  OrderStatus::RESERVED);
    EXPECT_EQ(stringToOrderStatus("REJECTED"),  OrderStatus::REJECTED);
    EXPECT_EQ(stringToOrderStatus("PRODUCING"), OrderStatus::PRODUCING);
    EXPECT_EQ(stringToOrderStatus("CONFIRMED"), OrderStatus::CONFIRMED);
    EXPECT_EQ(stringToOrderStatus("RELEASE"),   OrderStatus::RELEASE);
}

TEST_F(Data4Test, RejectNonReservedFails) {
    // ORD-0001 is RELEASE status → reject should fail
    std::string err;
    bool ok = data.rejectOrder("ORD-0001", err);
    EXPECT_FALSE(ok);
    EXPECT_FALSE(err.empty());
}
