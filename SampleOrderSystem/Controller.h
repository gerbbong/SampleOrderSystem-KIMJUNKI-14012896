#pragma once
#include "Model.h"
#include <string>

// 메인 루프
void runApp(AppData& data, const std::string& dataFile);

// 서브 컨트롤러
void runSampleMenu(AppData& data, const std::string& dataFile);
void runOrderMenu(AppData& data, const std::string& dataFile);
void runMonitorMenu(const AppData& data);
void runProductionMenu(const AppData& data);
void runShipmentMenu(AppData& data, const std::string& dataFile);

// 입력 헬퍼
std::string inputLine(const std::string& prompt);
int inputInt(const std::string& prompt);
double inputDouble(const std::string& prompt);
