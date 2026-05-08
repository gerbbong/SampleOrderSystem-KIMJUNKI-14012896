#include <iostream>
#include <string>
#include <windows.h>
#include "Model.h"
#include "DataManager.h"
#include "Controller.h"
#include <gtest/gtest.h>

static const std::string DATA_FILE = "Data.json";

int main(int argc, char* argv[]) {
    // 한국어 콘솔 출력 설정
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);

    // "--test" 인자가 있으면 단위 테스트 실행
    if (argc > 1 && std::string(argv[1]) == "--test") {
        ::testing::InitGoogleTest(&argc, argv);
        return RUN_ALL_TESTS();
    }

    AppData data;

    // 데이터 파일 로드
    if (DataManager::load(DATA_FILE, data)) {
        std::cout << "  [Data.json 로드 완료] 시료: " << data.samples.size()
            << "개, 주문: " << data.orders.size() << "건\n";
    } else {
        std::cout << "  [새로운 세션] Data.json 파일이 없거나 로드 실패.\n";
    }

    // 생산 완료 시 자동 저장 콜백 (lock 외부에서 호출됨)
    data.saveCallback = [&]() {
        std::lock_guard<std::mutex> lock(data.mtx);
        DataManager::save(DATA_FILE, data);
    };

    // 생산 시뮬레이션 스레드 시작
    data.startProduction();

    // 메인 루프
    runApp(data, DATA_FILE);

    // 종료 시 저장
    data.stopProduction();
    {
        std::lock_guard<std::mutex> lock(data.mtx);
        DataManager::save(DATA_FILE, data);
    }

    return 0;
}
