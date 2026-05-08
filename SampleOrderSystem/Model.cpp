#include "Model.h"
#include <cmath>
#include <algorithm>
#include <chrono>
#include <ctime>
#include <cstdio>

std::string orderStatusToString(OrderStatus s) {
    switch (s) {
    case OrderStatus::RESERVED:  return "RESERVED";
    case OrderStatus::REJECTED:  return "REJECTED";
    case OrderStatus::PRODUCING: return "PRODUCING";
    case OrderStatus::CONFIRMED: return "CONFIRMED";
    case OrderStatus::RELEASE:   return "RELEASE";
    default:                     return "UNKNOWN";
    }
}

OrderStatus stringToOrderStatus(const std::string& s) {
    if (s == "RESERVED")  return OrderStatus::RESERVED;
    if (s == "REJECTED")  return OrderStatus::REJECTED;
    if (s == "PRODUCING") return OrderStatus::PRODUCING;
    if (s == "CONFIRMED") return OrderStatus::CONFIRMED;
    if (s == "RELEASE")   return OrderStatus::RELEASE;
    return OrderStatus::RESERVED;
}

AppData::~AppData() {
    stopProduction();
}

void AppData::startProduction() {
    running = true;
    prodThread = std::thread(&AppData::productionWorker, this);
}

void AppData::stopProduction() {
    running = false;
    if (prodThread.joinable())
        prodThread.join();
}

bool AppData::addSample(const Sample& s) {
    if (samples.size() >= 999) return false;
    for (auto& e : samples)
        if (e.id == s.id) return false;
    samples.push_back(s);
    return true;
}

Sample* AppData::getSampleById(const std::string& id) {
    for (auto& s : samples)
        if (s.id == id) return &s;
    return nullptr;
}

const Sample* AppData::getSampleById(const std::string& id) const {
    for (auto& s : samples)
        if (s.id == id) return &s;
    return nullptr;
}

static std::string getCurrentTime() {
    auto now = std::chrono::system_clock::now();
    std::time_t t = std::chrono::system_clock::to_time_t(now);
    struct tm tm_info;
    localtime_s(&tm_info, &t);
    char buf[32];
    strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &tm_info);
    return std::string(buf);
}

std::string AppData::nextOrderNumber() {
    lastOrderNum++;
    if (lastOrderNum > 9999) lastOrderNum = 1;
    char buf[10];
    snprintf(buf, sizeof(buf), "ORD-%04d", lastOrderNum);
    return std::string(buf);
}

bool AppData::createOrder(Order& o) {
    if (orders.size() >= 100) return false;
    o.orderNumber = nextOrderNumber();
    o.status = OrderStatus::RESERVED;
    o.createdAt = getCurrentTime();
    orders.push_back(o);
    return true;
}

bool AppData::approveOrder(const std::string& orderNum, std::string& errMsg) {
    Order* order = nullptr;
    for (auto& o : orders)
        if (o.orderNumber == orderNum) { order = &o; break; }

    if (!order) { errMsg = "주문을 찾을 수 없습니다."; return false; }
    if (order->status != OrderStatus::RESERVED) {
        errMsg = "RESERVED 상태의 주문만 승인할 수 있습니다.";
        return false;
    }

    Sample* sample = getSampleById(order->sampleId);
    if (!sample) { errMsg = "시료를 찾을 수 없습니다."; return false; }

    if (sample->inventory >= order->quantity) {
        sample->inventory -= order->quantity;
        order->status = OrderStatus::CONFIRMED;
    } else {
        order->status = OrderStatus::PRODUCING;
        enqueueProduction(*order, *sample);
    }
    return true;
}

bool AppData::rejectOrder(const std::string& orderNum, std::string& errMsg) {
    for (auto& o : orders) {
        if (o.orderNumber == orderNum) {
            if (o.status != OrderStatus::RESERVED) {
                errMsg = "RESERVED 상태의 주문만 거절할 수 있습니다.";
                return false;
            }
            o.status = OrderStatus::REJECTED;
            return true;
        }
    }
    errMsg = "주문을 찾을 수 없습니다.";
    return false;
}

bool AppData::shipOrder(const std::string& orderNum, std::string& errMsg) {
    for (auto& o : orders) {
        if (o.orderNumber == orderNum) {
            if (o.status != OrderStatus::CONFIRMED) {
                errMsg = "CONFIRMED 상태의 주문만 출고할 수 있습니다.";
                return false;
            }
            o.status = OrderStatus::RELEASE;
            return true;
        }
    }
    errMsg = "주문을 찾을 수 없습니다.";
    return false;
}

void AppData::enqueueProduction(const Order& order, Sample& sample) {
    int shortage = order.quantity - sample.inventory;
    if (shortage <= 0) return;

    int actualProd = (int)std::ceil((double)shortage / (sample.yieldRate * 0.9));

    sample.inventory = 0; // 기존 재고 전량 소진

    ProductionJob job;
    job.orderNumber = order.orderNumber;
    job.sampleId = order.sampleId;
    job.actualProdCount = actualProd;
    job.shortage = shortage;
    job.producedCount = 0;
    job.secPerItem = sample.avgProductionTime; // 1초 = 1분 시뮬레이션
    job.started = false;
    prodQueue.push_back(job);
}

int AppData::totalInventory() const {
    int total = 0;
    for (auto& s : samples) total += s.inventory;
    return total;
}

int AppData::producingCount() const {
    return (!prodQueue.empty() && prodQueue.front().started) ? 1 : 0;
}

int AppData::waitingCount() const {
    if (prodQueue.empty()) return 0;
    int cnt = (int)prodQueue.size();
    if (prodQueue.front().started) cnt--;
    return cnt > 0 ? cnt : 0;
}

void AppData::productionWorker() {
    while (running) {
        bool jobCompleted = false;
        {
            std::lock_guard<std::mutex> lock(mtx);
            if (!prodQueue.empty()) {
                ProductionJob& job = prodQueue.front();

                if (!job.started) {
                    job.startTime = std::chrono::steady_clock::now();
                    job.started = true;
                }

                auto now = std::chrono::steady_clock::now();
                double elapsed = std::chrono::duration<double>(now - job.startTime).count();
                int shouldProduce = std::min((int)(elapsed / job.secPerItem), job.actualProdCount);
                job.producedCount = shouldProduce;

                if (job.producedCount >= job.actualProdCount) {
                    Sample* sample = getSampleById(job.sampleId);
                    for (auto& o : orders) {
                        if (o.orderNumber == job.orderNumber && sample) {
                            int goodItems = (int)(job.actualProdCount * sample->yieldRate);
                            if (goodItems < job.shortage) goodItems = job.shortage;
                            sample->inventory = goodItems - job.shortage;
                            o.status = OrderStatus::CONFIRMED;
                            break;
                        }
                    }
                    prodQueue.pop_front();
                    jobCompleted = true;
                }
            }
        }
        if (jobCompleted && saveCallback) saveCallback();
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
}
