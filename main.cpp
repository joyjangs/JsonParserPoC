#include <fstream>
#include <iostream>
#include <limits>
#include <optional>
#include <vector>

#include "Database.h"

// 사용자가 잘못된 입력(문자 등)을 했을 때 콘솔 입력 상태를 정리해주는 함수.
// std::cin >> 정수; 처럼 읽다가 실패하면 cin이 "오류 상태"에 빠져서
// 그 다음 입력들도 계속 실패하게 되는데, 이를 막기 위해 상태를 초기화하고
// 잘못 들어온 나머지 줄 내용을 버려준다.
void clearInputError() {
    std::cin.clear();
    std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
}

// 한 줄을 정수로 읽어들이는 공통 헬퍼. 실패하면 false를 반환하고 입력 상태를 정리해둔다.
bool readInt(const std::string& prompt, int& out) {
    std::cout << prompt;
    if (!(std::cin >> out)) {
        clearInputError();
        std::cout << "숫자를 입력해주세요.\n";
        return false;
    }
    // cin >> out 은 숫자만 읽고 그 뒤의 줄바꿈 문자는 입력 버퍼에 남겨두므로,
    // 이어서 getline을 쓸 코드가 헛돌지 않도록 한 글자(줄바꿈)를 미리 버려준다.
    std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
    return true;
}

void printMenu() {
    std::cout << "\n===== JSON 연락처 관리 =====\n"
                 "1. 레코드 추가 (Create)\n"
                 "2. 레코드 조회 (Read)\n"
                 "3. 레코드 수정 (Update)\n"
                 "4. 레코드 삭제 (Delete)\n"
                 "5. 일괄 처리 (검색 결과 일괄 수정/삭제)\n"
                 "6. 삭제된 레코드 조회/복구\n"
                 "7. 변경 이력 보기\n"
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

// 검색 결과(JsonArray)에서 id 목록만 뽑아낸다 (일괄 처리 메뉴에서 사용).
std::vector<int> extractIds(const json::JsonArray& records) {
    std::vector<int> ids;
    ids.reserve(records.size());
    for (const json::JsonValue& record : records) {
        ids.push_back(static_cast<int>(record.at("id").asNumber()));
    }
    return ids;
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
    std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');

    std::cout << "이메일: ";
    std::getline(std::cin, email);

    // createRecord는 이름/나이/이메일 형식이 잘못됐거나 이메일이 중복되면
    // DatabaseException을 던진다. 여기서 잡아서 사용자에게 안내하고, 저장은 이루어지지 않는다.
    try {
        db.createRecord(name, age, email);
    } catch (const DatabaseException& e) {
        std::cout << "입력 오류: " << e.what() << "\n";
    }
}

// 정렬 기준 필드와 방향을 입력받아 정렬된 전체 목록을 보여준다.
void handleReadSorted(const Database& db) {
    std::string fieldName;
    std::cout << "정렬 기준 필드(name/age/email): ";
    std::getline(std::cin, fieldName);

    std::cout << "정렬 방향 (1: 오름차순, 2: 내림차순): ";
    int direction = 0;
    if (!readInt("", direction)) return;

    SortOrder order = (direction == 2) ? SortOrder::Descending : SortOrder::Ascending;
    printRecords(db.getAllRecordsSorted(fieldName, order));
}

// 페이지 크기와 페이지 번호(1부터 시작)를 입력받아 그 구간만 보여준다.
void handleReadPaged(const Database& db) {
    int pageSize = 0;
    if (!readInt("페이지 크기: ", pageSize) || pageSize <= 0) {
        std::cout << "페이지 크기는 1 이상이어야 합니다.\n";
        return;
    }
    int pageNumber = 0;
    if (!readInt("페이지 번호 (1부터): ", pageNumber) || pageNumber <= 0) {
        std::cout << "페이지 번호는 1 이상이어야 합니다.\n";
        return;
    }

    json::JsonArray all = db.getAllRecords();
    size_t offset = static_cast<size_t>(pageNumber - 1) * static_cast<size_t>(pageSize);
    json::JsonArray page = Database::paginate(all, offset, static_cast<size_t>(pageSize));

    size_t totalPages = (all.empty()) ? 0 : (all.size() + static_cast<size_t>(pageSize) - 1) /
                                                 static_cast<size_t>(pageSize);
    std::cout << "전체 " << all.size() << "건, 총 " << totalPages << "페이지 중 " << pageNumber
              << "페이지\n";
    printRecords(page);
}

// CompareOp 이름을 입력받아 enum으로 변환한다. 잘못된 입력이면 nullopt.
std::optional<CompareOp> parseCompareOp(const std::string& text) {
    if (text == "contains") return CompareOp::Contains;
    if (text == "equals") return CompareOp::Equals;
    if (text == "gte") return CompareOp::GreaterEqual;
    if (text == "lte") return CompareOp::LessEqual;
    return std::nullopt;
}

// 여러 검색 조건을 입력받아 AND로 조합해 검색한다.
void handleReadConditions(const Database& db) {
    std::vector<SearchCondition> conditions;

    std::cout << "조건을 하나씩 입력하세요. 필드명을 빈 값으로 두면 입력을 마칩니다.\n"
                 "비교 방식: contains(포함) / equals(일치) / gte(이상) / lte(이하)\n";

    while (true) {
        std::string fieldName;
        std::cout << "필드명(name/age/email, 종료하려면 Enter): ";
        std::getline(std::cin, fieldName);
        if (fieldName.empty()) break;

        std::string opText;
        std::cout << "비교 방식(contains/equals/gte/lte): ";
        std::getline(std::cin, opText);
        std::optional<CompareOp> op = parseCompareOp(opText);
        if (!op.has_value()) {
            std::cout << "알 수 없는 비교 방식입니다. 이 조건은 건너뜁니다.\n";
            continue;
        }

        std::string value;
        std::cout << "비교할 값: ";
        std::getline(std::cin, value);

        conditions.push_back(SearchCondition{fieldName, value, *op});
    }

    if (conditions.empty()) {
        std::cout << "조건이 없어 검색을 취소합니다.\n";
        return;
    }

    printRecords(db.findByConditions(conditions));
}

// Read 메뉴를 처리하는 함수. 조회 방식을 다시 선택하게 하는 하위 메뉴 형태로 구성했다.
void handleRead(const Database& db) {
    std::cout << "\n---- 조회 방법 선택 ----\n"
                 "1. 전체 목록 조회\n"
                 "2. id로 단건 조회\n"
                 "3. 특정 필드 값으로 검색\n"
                 "4. 정렬해서 조회\n"
                 "5. 페이지 단위로 조회\n"
                 "6. 복합 조건 검색 (여러 조건 AND)\n"
                 "선택: ";

    int subChoice = -1;
    if (!(std::cin >> subChoice)) {
        clearInputError();
        std::cout << "잘못된 입력입니다.\n";
        return;
    }
    std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');

    if (subChoice == 1) {
        // 전체 목록 조회: 삭제되지 않은 records를 그대로 출력한다.
        printRecords(db.getAllRecords());

    } else if (subChoice == 2) {
        // id로 단건 조회: findById는 찾으면 포인터를, 못 찾으면 nullptr을 반환한다.
        int id = 0;
        if (!readInt("조회할 id: ", id)) return;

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

    } else if (subChoice == 4) {
        handleReadSorted(db);

    } else if (subChoice == 5) {
        handleReadPaged(db);

    } else if (subChoice == 6) {
        handleReadConditions(db);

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
    int id = 0;
    if (!readInt("수정할 id: ", id)) return;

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

    // updateRecord는 값이 유효하지 않거나 이메일이 중복되면 DatabaseException을 던진다.
    try {
        if (db.updateRecord(id, name, age, email)) {
            std::cout << "[Update] id=" << id << " 레코드를 수정했습니다.\n";
        } else {
            // findById로 이미 존재를 확인했으므로 이 경로는 정상적으로는 오지 않는다.
            std::cout << "수정에 실패했습니다.\n";
        }
    } catch (const DatabaseException& e) {
        std::cout << "입력 오류: " << e.what() << "\n";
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
// (실제로는 소프트 삭제이므로 나중에 "삭제된 레코드 조회/복구" 메뉴에서 되돌릴 수 있지만,
//  사용자 입장에서는 여전히 "되돌리기 번거로운 작업"이므로 최종 확인을 받는다.)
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
// (검색 결과 전체를 한 번에 지우고 싶다면 5번 "일괄 처리" 메뉴를 사용한다.)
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
        int id = 0;
        if (!readInt("삭제할 id: ", id)) return;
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

        int id = 0;
        if (!readInt("삭제할 id 입력 (취소하려면 0): ", id)) return;

        if (id == 0) {
            std::cout << "삭제를 취소했습니다.\n";
            return;
        }

        deleteById(db, id);

    } else {
        std::cout << "잘못된 선택입니다.\n";
    }
}

// 검색 조건(필드/키워드)을 입력받아 findByField를 실행하고, 결과가 있으면 반환한다.
// 결과가 없으면 안내만 출력하고 빈 배열을 반환한다 (일괄 처리 메뉴에서 공통으로 사용).
json::JsonArray searchForBulk(const Database& db) {
    std::string fieldName;
    std::string keyword;

    std::cout << "검색할 필드명(name/age/email): ";
    std::getline(std::cin, fieldName);

    std::cout << "검색어: ";
    std::getline(std::cin, keyword);

    json::JsonArray found = db.findByField(fieldName, keyword);
    if (found.empty()) {
        std::cout << "조건에 맞는 레코드가 없습니다.\n";
        return found;
    }

    std::cout << "검색 결과 (" << found.size() << "건):\n";
    printRecords(found);
    return found;
}

// 검색 결과 전체를 한 번에 삭제한다. 여러 명을 한꺼번에 지우는 작업이므로
// 대상 목록을 보여준 뒤 반드시 최종 확인(y/n)을 받는다.
void handleBulkDelete(Database& db) {
    json::JsonArray found = searchForBulk(db);
    if (found.empty()) return;

    if (!confirmYesNo("위 " + std::to_string(found.size()) + "건을 모두 삭제하시겠습니까? (y/n): ")) {
        std::cout << "삭제를 취소했습니다.\n";
        return;
    }

    std::vector<int> deletedIds = db.deleteRecords(extractIds(found));
    std::cout << "[Bulk Delete] " << deletedIds.size() << "건을 삭제했습니다.\n";
}

// 검색 결과 전체에 동일한 수정 내용을 적용한다.
void handleBulkUpdate(Database& db) {
    json::JsonArray found = searchForBulk(db);
    if (found.empty()) return;

    std::cout << "위 " << found.size() << "건에 공통으로 적용할 값만 입력하세요. 유지하려면 Enter.\n";
    std::optional<std::string> name = readOptionalLine("새 이름: ");
    std::optional<int> age = readOptionalInt("새 나이: ");
    std::optional<std::string> email = readOptionalLine("새 이메일: ");

    if (!name.has_value() && !age.has_value() && !email.has_value()) {
        std::cout << "변경할 값이 없어 취소합니다.\n";
        return;
    }

    // email을 여러 레코드에 동시에 같은 값으로 바꾸면 서로 중복이 되므로,
    // 검색 결과가 2건 이상일 때 email 일괄 변경은 애초에 의미가 없다. 사용자에게 알려준다.
    if (email.has_value() && found.size() > 1) {
        std::cout << "이메일은 레코드마다 고유해야 하므로, 2건 이상 일괄 수정 시에는 적용되지 않습니다.\n";
        email = std::nullopt;
    }

    try {
        std::vector<int> updatedIds = db.updateRecords(extractIds(found), name, age, email);
        std::cout << "[Bulk Update] " << updatedIds.size() << "건을 수정했습니다.\n";
    } catch (const DatabaseException& e) {
        std::cout << "입력 오류: " << e.what() << "\n";
    }
}

// 일괄 처리(Bulk) 메뉴. 검색 결과 전체를 대상으로 삭제 또는 수정을 한 번에 수행한다.
void handleBulk(Database& db) {
    std::cout << "\n---- 일괄 처리 ----\n"
                 "1. 검색 결과 일괄 삭제\n"
                 "2. 검색 결과 일괄 수정\n"
                 "선택: ";

    int subChoice = -1;
    if (!(std::cin >> subChoice)) {
        clearInputError();
        std::cout << "잘못된 입력입니다.\n";
        return;
    }
    std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');

    if (subChoice == 1) {
        handleBulkDelete(db);
    } else if (subChoice == 2) {
        handleBulkUpdate(db);
    } else {
        std::cout << "잘못된 선택입니다.\n";
    }
}

// 소프트 삭제된 레코드 조회/복구 메뉴.
void handleDeletedRecords(Database& db) {
    std::cout << "\n---- 삭제된 레코드 ----\n"
                 "1. 목록 보기\n"
                 "2. id로 복구\n"
                 "선택: ";

    int subChoice = -1;
    if (!(std::cin >> subChoice)) {
        clearInputError();
        std::cout << "잘못된 입력입니다.\n";
        return;
    }
    std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');

    if (subChoice == 1) {
        printRecords(db.getDeletedRecords());

    } else if (subChoice == 2) {
        printRecords(db.getDeletedRecords());

        int id = 0;
        if (!readInt("복구할 id: ", id)) return;

        if (db.restoreRecord(id)) {
            std::cout << "[Restore] id=" << id << " 레코드를 복구했습니다.\n";
        } else {
            std::cout << "id=" << id << " 는 삭제된 레코드가 아니거나 존재하지 않습니다.\n";
        }

    } else {
        std::cout << "잘못된 선택입니다.\n";
    }
}

// history.jsonl 파일을 한 줄씩(JSON Lines) 읽어 변경 이력을 출력한다.
// 파일이 없거나 비어있으면 이력이 없다고 안내한다.
void handleHistory() {
    std::ifstream log("history.jsonl");
    if (!log) {
        std::cout << "아직 기록된 이력이 없습니다.\n";
        return;
    }

    std::string line;
    int count = 0;
    while (std::getline(log, line)) {
        if (line.empty()) continue;
        try {
            json::JsonValue entry = json::parse(line);
            std::cout << entry.at("timestamp").asString() << " [" << entry.at("action").asString()
                       << "] id=" << static_cast<long long>(entry.at("recordId").asNumber()) << "\n";
            ++count;
        } catch (const json::JsonParseException&) {
            // 손상된 줄은 건너뛰고 나머지는 계속 출력한다.
        }
    }

    if (count == 0) {
        std::cout << "아직 기록된 이력이 없습니다.\n";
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
        } else if (choice == 5) {
            handleBulk(db);
        } else if (choice == 6) {
            handleDeletedRecords(db);
        } else if (choice == 7) {
            handleHistory();
        } else {
            std::cout << "잘못된 선택입니다. 다시 입력해주세요.\n";
        }
    }

    return 0;
}
