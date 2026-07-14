#include <iostream>
#include <limits>

#include "Database.h"

// 사용자가 잘못된 입력(문자 등)을 했을 때 콘솔 입력 상태를 정리해주는 함수.
// std::cin >> 정수; 처럼 읽다가 실패하면 cin이 "오류 상태"에 빠져서
// 그 다음 입력들도 계속 실패하게 되는데, 이를 막기 위해 상태를 초기화하고
// 잘못 들어온 나머지 줄 내용을 버려준다.
void clearInputError() {
    std::cin.clear();
    std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
}

void printMenu() {
    std::cout << "\n===== JSON 연락처 관리 =====\n"
                 "1. 레코드 추가 (Create)\n"
                 "2. 레코드 조회 (Read)\n"
                 "3. 레코드 수정 (Update)    - 다음 단계에서 구현\n"
                 "4. 레코드 삭제 (Delete)    - 다음 단계에서 구현\n"
                 "0. 종료\n"
                 "선택: ";
}

// 레코드 하나(JsonValue, object 타입)를 한 줄로 예쁘게 출력해주는 함수.
// Read 관련 메뉴들(전체 조회/단건 조회/검색)에서 공통으로 사용한다.
void printRecord(const json::JsonValue& record) {
    std::cout << "id=" << static_cast<long long>(record.at("id").asNumber())
              << ", name=" << record.at("name").asString()
              << ", age=" << static_cast<long long>(record.at("age").asNumber())
              << ", email=" << record.at("email").asString() << "\n";
}

// 여러 레코드가 들어있는 JSON 배열을 한 줄씩 출력해주는 함수.
void printRecords(const json::JsonArray& records) {
    if (records.empty()) {
        std::cout << "(조건에 맞는 레코드가 없습니다)\n";
        return;
    }
    for (const json::JsonValue& record : records) {
        printRecord(record);
    }
}

// Create 메뉴를 처리하는 함수. 사용자에게 이름/나이/이메일을 입력받아
// Database::createRecord를 호출한다.
//
// 이름/이메일은 std::getline으로 한 줄 전체를 읽는다.
// std::cin >> 문자열; 은 공백을 기준으로 한 "단어"만 읽기 때문에
// "홍 길동"처럼 공백이 들어간 이름을 입력하면 잘려버린다. getline은
// 줄바꿈(\n) 전까지 전체를 읽어오므로 이런 문제가 없다.
void handleCreate(Database& db) {
    std::string name;
    std::string email;
    int age = 0;

    std::cout << "이름: ";
    std::getline(std::cin, name);

    std::cout << "나이: ";
    while (!(std::cin >> age)) {
        std::cout << "숫자로 입력해주세요. 나이: ";
        clearInputError();
    }
    // cin >> age 는 숫자만 읽고 그 뒤의 줄바꿈 문자는 입력 버퍼에 남겨둔다.
    // 이 상태로 바로 getline을 호출하면 그 남은 줄바꿈만 읽고 끝나버리므로,
    // 한 글자(줄바꿈)를 미리 버려준다.
    std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');

    std::cout << "이메일: ";
    std::getline(std::cin, email);

    db.createRecord(name, age, email);
}

// Read 메뉴를 처리하는 함수. "전체 조회 / id 단건 조회 / 필드로 검색" 중
// 하나를 다시 선택하게 하는 하위 메뉴 형태로 구성했다.
void handleRead(const Database& db) {
    std::cout << "\n---- 조회 방법 선택 ----\n"
                 "1. 전체 목록 조회\n"
                 "2. id로 단건 조회\n"
                 "3. 특정 필드 값으로 검색\n"
                 "선택: ";

    int subChoice = -1;
    if (!(std::cin >> subChoice)) {
        clearInputError();
        std::cout << "잘못된 입력입니다.\n";
        return;
    }
    std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');

    if (subChoice == 1) {
        // 전체 목록 조회: records 배열 전체를 그대로 출력한다.
        printRecords(db.getAllRecords());

    } else if (subChoice == 2) {
        // id로 단건 조회: findById는 찾으면 포인터를, 못 찾으면 nullptr을 반환한다.
        std::cout << "조회할 id: ";
        int id = 0;
        if (!(std::cin >> id)) {
            clearInputError();
            std::cout << "숫자를 입력해주세요.\n";
            return;
        }
        std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');

        const json::JsonValue* record = db.findById(id);
        if (record == nullptr) {
            std::cout << "id=" << id << " 레코드를 찾을 수 없습니다.\n";
        } else {
            printRecord(*record);
        }

    } else if (subChoice == 3) {
        // 필드로 검색: 어떤 필드(name/age/email)에서 어떤 키워드를 찾을지 입력받는다.
        std::string fieldName;
        std::string keyword;

        std::cout << "검색할 필드명(name/age/email): ";
        std::getline(std::cin, fieldName);

        std::cout << "검색어: ";
        std::getline(std::cin, keyword);

        json::JsonArray found = db.findByField(fieldName, keyword);
        printRecords(found);

    } else {
        std::cout << "잘못된 선택입니다.\n";
    }
}

int main() {
    // data.json 이라는 파일을 이 프로그램의 "데이터베이스"로 사용한다.
    Database db("data.json");
    db.load();

    while (true) {
        printMenu();

        int choice = -1;
        if (!(std::cin >> choice)) {
            clearInputError();
            continue;
        }
        // 위에서 설명한 것과 같은 이유로, 메뉴 번호(choice)를 읽은 뒤
        // 남아있는 줄바꿈 문자를 지워야 handleCreate 안의 getline이 정상 동작한다.
        std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');

        if (choice == 0) {
            std::cout << "프로그램을 종료합니다.\n";
            break;
        } else if (choice == 1) {
            handleCreate(db);
        } else if (choice == 2) {
            handleRead(db);
        } else if (choice == 3 || choice == 4) {
            std::cout << "아직 구현되지 않은 기능입니다.\n";
        } else {
            std::cout << "잘못된 선택입니다. 다시 입력해주세요.\n";
        }
    }

    return 0;
}
