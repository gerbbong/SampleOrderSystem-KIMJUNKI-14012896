#pragma once
#include <string>
#include <vector>
#include <deque>
#include <mutex>
#include <thread>
#include <atomic>
#include <chrono>
#include <functional>

enum class OrderStatus {
    RESERVED,
    REJECTED,
    PRODUCING,
    CONFIRMED,
    RELEASE
};

std::string orderStatusToString(OrderStatus s);
OrderStatus stringToOrderStatus(const std::string& s);

struct Sample {
    std::string id;
    std::string name;
    double avgProductionTime; // min/ea (시뮬레이션: sec/ea)
    double yieldRate;
    int inventory;
};

struct Order {
    std::string orderNumber;
    std::string customer;
    std::string sampleId;
    int quantity;
    OrderStatus status;
    std::string createdAt;
};

struct ProductionJob {
    std::string orderNumber;
    std::string sampleId;
    int actualProdCount;
    int shortage;
    int producedCount;
    double secPerItem;
    std::chrono::steady_clock::time_point startTime;
    bool started;
};

class AppData {
public:
    std::vector<Sample> samples;
    std::vector<Order> orders;
    std::deque<ProductionJob> prodQueue;
    int lastOrderNum = 0;

    mutable std::mutex mtx;
    std::atomic<bool> running{ false };
    std::thread prodThread;
    std::function<void()> saveCallback;

    AppData() = default;
    ~AppData();
    AppData(const AppData&) = delete;
    AppData& operator=(const AppData&) = delete;

    void startProduction();
    void stopProduction();

    bool addSample(const Sample& s);
    Sample* getSampleById(const std::string& id);
    const Sample* getSampleById(const std::string& id) const;

    std::string nextOrderNumber();
    bool createOrder(Order& o);
    bool approveOrder(const std::string& orderNum, std::string& errMsg);
    bool rejectOrder(const std::string& orderNum, std::string& errMsg);
    bool shipOrder(const std::string& orderNum, std::string& errMsg);

    int totalInventory() const;
    int producingCount() const;
    int waitingCount() const;

private:
    void productionWorker();
    void enqueueProduction(const Order& order, Sample& sample);
};
