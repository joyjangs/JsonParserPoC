#include <iostream>
#include <limits>
#include <optional>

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
                 "3. 레코드 수정 (Update)\n"
                 "4. 레코드 삭제 (Delete)\n"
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

// 한 줄을 입력받아서, 빈 줄이면 "값 유지"라는 뜻으로 std::nullopt를 반환하는 함수.
// Update에서 "Enter만 누르면 기존 값 유지" 동작을 구현하는 데 사용한다.
std::optional<std::string> readOptionalLine(const std::string& prompt) {
    std::cout << prompt;
    std::string line;
    std::getline(std::cin, line);
    if (line.empty()) {
        return std::nullopt;
    }
    return line;
}

// 위와 같은 역할이지만 숫자(나이) 입력용.
// 빈 줄이면 nullopt, 숫자가 아닌 값이 들어오면 다시 입력받는다.
std::optional<int> readOptionalInt(const std::string& prompt) {
    while (true) {
        std::cout << prompt;
        std::string line;
        std::getline(std::cin, line);
        if (line.empty()) {
            return std::nullopt;
        }
        try {
            return std::stoi(line);
        } catch (const std::exception&) {
            std::cout << "숫자로 입력하거나, 값을 유지하려면 그냥 Enter를 눌러주세요.\n";
        }
    }
}

// Update 메뉴를 처리하는 함수.
// 1) id로 기존 레코드를 찾아서 보여주고
// 2) 필드별로 "새 값(바꿀 때) 또는 빈 입력(유지할 때)"을 받아서
// 3) Database::updateRecord에 넘겨 실제로 수정한다.
void handleUpdate(Database& db) {
    std::cout << "수정할 id: ";
    int id = 0;
    if (!(std::cin >> id)) {
        clearInputError();
        std::cout << "숫자를 입력해주세요.\n";
        return;
    }
    std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');

    // id가 존재하는지 먼저 확인하고, 사용자가 뭘 고치는지 알 수 있게 현재 값을 보여준다.
    const json::JsonValue* record = db.findById(id);
    if (record == nullptr) {
        std::cout << "id=" << id << " 레코드를 찾을 수 없습니다.\n";
        return;
    }
    std::cout << "현재 값 -> ";
    printRecord(*record);
    std::cout << "바꿀 값만 입력하세요. 그대로 두려면 Enter만 누르면 됩니다.\n";

    std::optional<std::string> name = readOptionalLine("새 이름: ");
    std::optional<int> age = readOptionalInt("새 나이: ");
    std::optional<std::string> email = readOptionalLine("새 이메일: ");

    if (db.updateRecord(id, name, age, email)) {
        std::cout << "[Update] id=" << id << " 레코드를 수정했습니다.\n";
    } else {
        // findById로 이미 존재를 확인했으므로 이 경로는 정상적으로는 오지 않는다.
        std::cout << "수정에 실패했습니다.\n";
    }
}

// "y" 또는 "n"으로 최종 확인을 받는 함수. 삭제처럼 되돌릴 수 없는 작업 전에 사용한다.
// y/Y를 입력해야만 true를 반환하고, 그 외에는 모두 취소(false)로 취급한다.
bool confirmYesNo(const std::string& prompt) {
    std::cout << prompt;
    std::string answer;
    std::getline(std::cin, answer);
    return answer == "y" || answer == "Y";
}

// id를 직접 입력받아 삭제하는, Delete의 가장 기본적인 경로.
// 삭제는 되돌릴 수 없으므로, 지우기 전에 대상 레코드를 보여주고 최종 확인(y/n)을 받는다.
void deleteById(Database& db, int id) {
    const json::JsonValue* record = db.findById(id);
    if (record == nullptr) {
        std::cout << "id=" << id << " 레코드를 찾을 수 없습니다.\n";
        return;
    }

    std::cout << "삭제 대상 -> ";
    printRecord(*record);

    if (!confirmYesNo("정말 삭제하시겠습니까? (y/n): ")) {
        std::cout << "삭제를 취소했습니다.\n";
        return;
    }

    if (db.deleteRecord(id)) {
        std::cout << "[Delete] id=" << id << " 레코드를 삭제했습니다.\n";
    }
}

// Delete 메뉴를 처리하는 함수.
// 1) id를 알고 있으면 바로 id로 삭제
// 2) id를 모르면 키워드로 후보를 검색한 뒤, 그중 지울 id를 골라서 삭제
//
// 키워드 검색은 여러 레코드가 걸릴 수 있기 때문에, "검색 결과를 보여주고
// 최종적으로는 반드시 id로 특정해서 지우는" 방식을 쓴다. 이렇게 하면
// 실수로 여러 명을 한꺼번에 지우는 사고를 막을 수 있다.
void handleDelete(Database& db) {
    std::cout << "\n---- 삭제 방법 선택 ----\n"
                 "1. id로 삭제\n"
                 "2. 키워드로 검색 후 삭제\n"
                 "선택: ";

    int subChoice = -1;
    if (!(std::cin >> subChoice)) {
        clearInputError();
        std::cout << "잘못된 입력입니다.\n";
        return;
    }
    std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');

    if (subChoice == 1) {
        std::cout << "삭제할 id: ";
        int id = 0;
        if (!(std::cin >> id)) {
            clearInputError();
            std::cout << "숫자를 입력해주세요.\n";
            return;
        }
        std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');

        deleteById(db, id);

    } else if (subChoice == 2) {
        std::string fieldName;
        std::string keyword;

        std::cout << "검색할 필드명(name/age/email): ";
        std::getline(std::cin, fieldName);

        std::cout << "검색어: ";
        std::getline(std::cin, keyword);

        json::JsonArray found = db.findByField(fieldName, keyword);
        if (found.empty()) {
            std::cout << "조건에 맞는 레코드가 없습니다.\n";
            return;
        }

        // 검색된 후보들을 보여주고, 그중 실제로 지울 id를 사용자가 직접 고르게 한다.
        // (검색 결과가 1건이어도 동일하게 id를 입력받아, "삭제는 항상 id 기준"이라는
        //  규칙을 일관되게 유지한다.)
        std::cout << "검색 결과:\n";
        printRecords(found);

        std::cout << "삭제할 id 입력 (취소하려면 0): ";
        int id = 0;
        if (!(std::cin >> id)) {
            clearInputError();
            std::cout << "숫자를 입력해주세요.\n";
            return;
        }
        std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');

        if (id == 0) {
            std::cout << "삭제를 취소했습니다.\n";
            return;
        }

        deleteById(db, id);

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
        } else if (choice == 3) {
            handleUpdate(db);
        } else if (choice == 4) {
            handleDelete(db);
        } else {
            std::cout << "잘못된 선택입니다. 다시 입력해주세요.\n";
        }
    }

    return 0;
}
