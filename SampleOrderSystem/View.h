#pragma once
#include "Model.h"
#include <string>
#include <vector>

// 공통
void printSeparator(char ch = '=', int len = 56);
void printHeader(const std::string& title);
void printMsg(const std::string& msg);
void printErr(const std::string& msg);

// 메인 메뉴
void showMainMenu(const AppData& data);

// 시료 관리
void showSampleMenu();
void showSampleList(const AppData& data);
void showSampleSearchResult(const std::vector<const Sample*>& results);
void showSampleDetail(const Sample& s);

// 주문 관리
void showOrderMenu();
void showReservedOrders(const AppData& data);

// 주문 승인/거절
void showApproveRejectMenu();

// 모니터링
void showMonitorMenu();
void showOrderMonitor(const AppData& data);
void showInventoryMonitor(const AppData& data);

// 생산 라인
void showProductionLine(const AppData& data);

// 출고 처리
void showShipmentMenu(const AppData& data);
