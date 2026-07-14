#include "Database.h"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>

namespace {

// 대소문자를 구분하지 않고 검색하기 위해, 문자열을 모두 소문자로 바꿔주는 함수.
// (예: "Kim" 과 "kim" 을 같은 검색어로 취급하고 싶을 때 사용)
std::string toLower(const std::string& text) {
    std::string result = text;
    std::transform(result.begin(), result.end(), result.begin(),
                    [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return result;
}

// JsonValue 하나를 검색/비교에 쓸 수 있는 일반 문자열로 바꿔주는 함수.
// name(string)이든 age(number)든 상관없이 "문자열로 바꾼 뒤 포함 여부"로 검색하기 위해 사용한다.
std::string toSearchableString(const json::JsonValue& value) {
    switch (value.type()) {
        case json::JsonType::String:
            return value.asString();
        case json::JsonType::Number: {
            double number = value.asNumber();
            // age처럼 정수인 경우가 많으므로, 정수면 소수점 없이 표시한다.
            if (number == static_cast<long long>(number)) {
                return std::to_string(static_cast<long long>(number));
            }
            return std::to_string(number);
        }
        case json::JsonType::Boolean:
            return value.asBool() ? "true" : "false";
        default:
            return "";
    }
}

// 레코드가 소프트 삭제된 상태인지 확인한다.
// "deleted" 키가 아예 없는(과거에 만들어진) 레코드는 삭제되지 않은 것으로 취급한다.
bool isDeleted(const json::JsonValue& record) {
    return record.contains("deleted") && record.at("deleted").asBool();
}

// ---- 유효성 검사 ----
// 완벽한 규칙 대신, 잘못 저장되는 값을 걸러내는 최소한의 기준만 둔다.

bool isValidName(const std::string& name) { return !name.empty(); }

bool isValidAge(int age) { return age >= 0 && age <= 150; }

bool isValidEmail(const std::string& email) {
    // "local@domain.tld" 최소 형태만 확인한다 (RFC 전체를 검증하지는 않음).
    size_t at = email.find('@');
    size_t dot = email.rfind('.');
    return at != std::string::npos && dot != std::string::npos && at > 0 && dot > at + 1 &&
           dot < email.size() - 1;
}

// createRecord에서 사용: name/age/email 모두 필수이므로 세 값을 한 번에 검사한다.
void ensureValidForCreate(const std::string& name, int age, const std::string& email) {
    if (!isValidName(name)) throw DatabaseException("이름은 비어 있을 수 없습니다.");
    if (!isValidAge(age)) throw DatabaseException("나이는 0~150 사이여야 합니다: " + std::to_string(age));
    if (!isValidEmail(email)) throw DatabaseException("이메일 형식이 올바르지 않습니다: " + email);
}

// updateRecord/updateRecords에서 사용: 값이 "들어온" 필드만 검사한다 (nullopt는 유지이므로 검사 대상 아님).
void ensureValidForUpdate(const std::optional<std::string>& name, const std::optional<int>& age,
                           const std::optional<std::string>& email) {
    if (name.has_value() && !isValidName(*name)) throw DatabaseException("이름은 비어 있을 수 없습니다.");
    if (age.has_value() && !isValidAge(*age)) {
        throw DatabaseException("나이는 0~150 사이여야 합니다: " + std::to_string(*age));
    }
    if (email.has_value() && !isValidEmail(*email)) {
        throw DatabaseException("이메일 형식이 올바르지 않습니다: " + *email);
    }
}

// 현재 시각을 "YYYY-MM-DD HH:MM:SS" 형태의 문자열로 만들어준다 (변경 이력 로깅용).
std::string currentTimestamp() {
    std::time_t now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm localTime{};
#if defined(_WIN32)
    localtime_s(&localTime, &now);
#else
    localtime_r(&now, &localTime);
#endif
    std::ostringstream oss;
    oss << std::put_time(&localTime, "%Y-%m-%d %H:%M:%S");
    return oss.str();
}

}  // namespace

Database::Database(std::string filePath) : filePath_(std::move(filePath)) {}

void Database::load() {
    try {
        // 기존 파일이 있으면 그대로 파싱해서 root_에 올린다.
        root_ = json::parseFile(filePath_);
    } catch (const json::JsonParseException&) {
        // 파일이 없거나 읽는 데 실패한 경우 → 처음 실행하는 상황으로 보고
        // 아래와 같은 "빈 데이터베이스" 구조를 새로 만든다.
        //
        // JsonValue()는 기본적으로 null 값인데, operator[]("key")로
        // 어떤 키에 처음 접근하면 JsonValue가 자동으로 object 타입으로 바뀐다.
        root_ = json::JsonValue();
        root_["nextId"] = json::JsonValue(1);         // 다음에 부여할 id는 1부터 시작
        root_["records"] = json::JsonValue(json::JsonArray{});  // 빈 배열([])로 초기화
    }
}

void Database::save() const {
    namespace fs = std::filesystem;

    // 1) 백업: 기존 파일이 있으면 덮어쓰기 전에 ".bak"으로 복사해둔다.
    //    저장한 값이 잘못됐거나 파일이 깨졌을 때, 최소한 "바로 이전 상태"로는 되돌릴 수 있게 하기 위함이다.
    if (fs::exists(filePath_)) {
        std::error_code backupError;
        fs::copy_file(filePath_, filePath_ + ".bak", fs::copy_options::overwrite_existing, backupError);
        // 백업 복사가 실패해도(backupError) 저장 자체를 막지는 않는다. 백업은 "있으면 좋은" 보조 장치다.
    }

    // 2) 원자적 쓰기: data.json을 바로 덮어쓰지 않고, 임시 파일에 전부 쓴 뒤
    //    성공했을 때만 원래 이름으로 교체(rename)한다.
    //    같은 디렉터리 안에서의 rename은 원자적으로 처리되므로, 쓰는 도중 프로그램이 죽어도
    //    (rename 전이라면) 원본 data.json은 손상되지 않고 그대로 남는다.
    std::string tempPath = filePath_ + ".tmp";
    json::saveFile(tempPath, root_, 2);
    fs::rename(tempPath, filePath_);
}

int Database::createRecord(const std::string& name, int age, const std::string& email) {
    // 저장하기 전에 값 자체가 올바른지, 이메일이 이미 쓰이고 있는지 확인한다.
    // 여기서 예외가 던져지면 아래의 push_back/save는 실행되지 않아 잘못된 값이 파일에 남지 않는다.
    ensureValidForCreate(name, age, email);
    if (emailExists(email, -1)) {
        throw DatabaseException("이미 사용 중인 이메일입니다: " + email);
    }

    // 1) 현재 사용할 id 값을 nextId에서 읽어온다.
    //    asNumber()는 JsonValue 안에 들어있는 double 값을 꺼내주는 함수다.
    //    JSON에는 "정수/실수" 구분이 따로 없고 그냥 숫자(Number) 하나뿐이라서
    //    내부적으로는 double로 저장되어 있다. 그래서 int로 쓸 때는 캐스팅해준다.
    int newId = static_cast<int>(root_["nextId"].asNumber());

    // 2) 새 레코드를 표현할 JSON 객체(object)를 하나 만든다.
    //    JsonValue newRecord; 는 처음엔 null이지만,
    //    아래처럼 operator[]로 키를 하나씩 채워주면 자동으로 object로 바뀐다.
    //    (JSON 객체는 결국 "키(key): 값(value)" 쌍들의 모음이다.)
    json::JsonValue newRecord;
    newRecord["id"] = json::JsonValue(newId);
    newRecord["name"] = json::JsonValue(name);
    newRecord["age"] = json::JsonValue(age);
    newRecord["email"] = json::JsonValue(email);
    newRecord["deleted"] = json::JsonValue(false);  // 새 레코드는 항상 "살아있는" 상태로 시작한다.

    // 3) 만든 레코드를 records 배열(array) 맨 뒤에 추가한다.
    //    JSON 배열은 순서가 있는 값들의 목록이라, push_back으로 끝에 이어붙인다.
    root_["records"].push_back(newRecord);

    // 4) 다음 레코드를 위해 nextId를 하나 증가시켜 저장해둔다.
    root_["nextId"] = json::JsonValue(newId + 1);

    // 5) 지금까지의 변경 내용을 바로 파일에 반영한다.
    //    (이 프로젝트에서는 "메모리에서 바꾼 즉시 파일도 갱신"하는 단순한 방식을 쓴다.)
    save();
    // 새로 만들어졌으므로 변경 전(before) 상태는 "없음(null)"으로 기록한다.
    appendHistory("create", newId, json::JsonValue(), newRecord);

    std::cout << "[Create] id=" << newId << " 레코드를 추가했습니다.\n";
    return newId;
}

// ---- Read ----

json::JsonArray Database::getAllRecords() const {
    json::JsonArray result;
    for (const json::JsonValue& record : root_.at("records").asArray()) {
        if (isDeleted(record)) continue;  // 소프트 삭제된 레코드는 일반 조회에서 제외한다.
        result.push_back(record);
    }
    return result;
}

const json::JsonValue* Database::findById(int id) const {
    const json::JsonArray& records = root_.at("records").asArray();

    // 배열을 처음부터 끝까지 순회(선형 탐색)하면서 id가 일치하는 레코드를 찾는다.
    // 레코드 수가 매우 많아지면 느려질 수 있지만, 이 프로젝트 규모에서는 충분히 빠르다.
    for (const json::JsonValue& record : records) {
        if (isDeleted(record)) continue;
        int recordId = static_cast<int>(record.at("id").asNumber());
        if (recordId == id) {
            return &record;  // 찾았으면 그 레코드를 가리키는 포인터를 반환
        }
    }
    return nullptr;  // 끝까지 못 찾았거나, 이미 삭제된 레코드면 nullptr
}

json::JsonArray Database::findByField(const std::string& fieldName, const std::string& keyword) const {
    const json::JsonArray& records = root_.at("records").asArray();
    json::JsonArray result;  // 조건에 맞는 레코드들만 따로 모아 담을 새 배열

    std::string lowerKeyword = toLower(keyword);

    for (const json::JsonValue& record : records) {
        if (isDeleted(record)) continue;
        // 레코드에 해당 필드(key) 자체가 없으면 검색 대상에서 제외한다.
        if (!record.contains(fieldName)) continue;

        std::string fieldValue = toLower(toSearchableString(record.at(fieldName)));

        // std::string::find는 부분 문자열을 찾고, 없으면 std::string::npos를 반환한다.
        // 즉 아래 조건은 "fieldValue 안에 lowerKeyword가 포함되어 있으면"이라는 뜻이다.
        if (fieldValue.find(lowerKeyword) != std::string::npos) {
            result.push_back(record);  // JsonValue를 복사해서 결과 배열에 담는다.
        }
    }

    return result;
}

bool Database::matchesCondition(const json::JsonValue& record, const SearchCondition& condition) const {
    if (!record.contains(condition.fieldName)) return false;
    const json::JsonValue& field = record.at(condition.fieldName);

    switch (condition.op) {
        case CompareOp::Contains:
            return toLower(toSearchableString(field)).find(toLower(condition.value)) != std::string::npos;
        case CompareOp::Equals:
            return toLower(toSearchableString(field)) == toLower(condition.value);
        case CompareOp::GreaterEqual:
        case CompareOp::LessEqual: {
            // 숫자 비교는 숫자 필드에만 의미가 있다 (age 등).
            if (!field.isNumber()) return false;
            try {
                double target = std::stod(condition.value);
                return condition.op == CompareOp::GreaterEqual ? field.asNumber() >= target
                                                                 : field.asNumber() <= target;
            } catch (const std::exception&) {
                // value가 숫자로 변환되지 않으면(예: 문자 입력) 조건을 만족하지 않는 것으로 처리한다.
                return false;
            }
        }
    }
    return false;
}

json::JsonArray Database::findByConditions(const std::vector<SearchCondition>& conditions) const {
    json::JsonArray result;

    for (const json::JsonValue& record : root_.at("records").asArray()) {
        if (isDeleted(record)) continue;

        // conditions에 담긴 모든 조건을 AND로 만족해야 결과에 포함시킨다.
        bool matchesAll = true;
        for (const SearchCondition& condition : conditions) {
            if (!matchesCondition(record, condition)) {
                matchesAll = false;
                break;
            }
        }
        if (matchesAll) result.push_back(record);
    }

    return result;
}

json::JsonArray Database::getAllRecordsSorted(const std::string& fieldName, SortOrder order) const {
    json::JsonArray sorted = getAllRecords();  // 삭제되지 않은 레코드만 정렬 대상으로 삼는다 (원본과 무관한 복사본).

    std::sort(sorted.begin(), sorted.end(), [&](const json::JsonValue& a, const json::JsonValue& b) {
        if (!a.contains(fieldName) || !b.contains(fieldName)) return false;
        const json::JsonValue& fa = a.at(fieldName);
        const json::JsonValue& fb = b.at(fieldName);

        // age처럼 숫자 필드는 숫자로 비교해야 "2" < "10"이 문자열 비교("10" < "2")처럼 깨지지 않는다.
        bool less = (fa.isNumber() && fb.isNumber()) ? fa.asNumber() < fb.asNumber()
                                                       : toSearchableString(fa) < toSearchableString(fb);
        return order == SortOrder::Ascending ? less : !less;
    });

    return sorted;
}

json::JsonArray Database::paginate(const json::JsonArray& source, size_t offset, size_t limit) {
    json::JsonArray result;
    for (size_t i = offset; i < source.size() && i < offset + limit; ++i) {
        result.push_back(source[i]);
    }
    return result;
}

json::JsonArray Database::getDeletedRecords() const {
    json::JsonArray result;
    for (const json::JsonValue& record : root_.at("records").asArray()) {
        if (isDeleted(record)) result.push_back(record);
    }
    return result;
}

// ---- 내부 공통 헬퍼 ----

json::JsonValue* Database::findMutable(int id) {
    // findById와 달리 여기서는 "수정"을 해야 하므로 const가 아닌 참조로 배열을 가져오고,
    // 삭제 여부와 무관하게 찾는다 (restoreRecord가 "삭제된" 레코드를 찾아야 하기 때문).
    json::JsonArray& records = root_["records"].asArray();
    for (json::JsonValue& record : records) {
        if (static_cast<int>(record.at("id").asNumber()) == id) return &record;
    }
    return nullptr;
}

bool Database::emailExists(const std::string& email, int excludeId) const {
    const json::JsonArray& records = root_.at("records").asArray();
    std::string target = toLower(email);

    for (const json::JsonValue& record : records) {
        // 소프트 삭제된 레코드의 이메일은 "반납된" 것으로 보고 중복 검사에서 제외한다.
        if (isDeleted(record)) continue;
        if (static_cast<int>(record.at("id").asNumber()) == excludeId) continue;
        if (toLower(record.at("email").asString()) == target) return true;
    }
    return false;
}

void Database::appendHistory(const std::string& action, int recordId, const json::JsonValue& before,
                              const json::JsonValue& after) const {
    // history.jsonl 파일에 한 줄씩(JSON Lines 형식) 이력을 덧붙인다.
    // records 전체를 매번 다시 쓰는 data.json과 달리, 로그는 끝에 한 줄만 추가하면 되므로
    // std::ios::app 모드로 열어서 매번 파일 전체를 다시 쓰지 않는다.
    json::JsonValue entry;
    entry["timestamp"] = json::JsonValue(currentTimestamp());
    entry["action"] = json::JsonValue(action);
    entry["recordId"] = json::JsonValue(recordId);
    entry["before"] = before;
    entry["after"] = after;

    std::ofstream log("history.jsonl", std::ios::app | std::ios::binary);
    if (!log) return;  // 이력 기록 실패는 CRUD 동작 자체를 막지 않는다.
    log << entry.dump() << "\n";
}

// ---- Update ----

bool Database::updateRecord(int id, const std::optional<std::string>& name, const std::optional<int>& age,
                             const std::optional<std::string>& email) {
    // 값이 들어온 필드부터 먼저 검증한다. 여기서 예외가 던져지면 아래 수정은 일어나지 않는다.
    ensureValidForUpdate(name, age, email);

    json::JsonValue* record = findMutable(id);
    if (record == nullptr || isDeleted(*record)) return false;  // 없거나 이미 삭제된 레코드는 수정 불가

    // 이메일을 바꾸려는 경우에만, 자기 자신을 제외하고 중복 여부를 확인한다.
    if (email.has_value() && emailExists(*email, id)) {
        throw DatabaseException("이미 사용 중인 이메일입니다: " + *email);
    }

    json::JsonValue before = *record;  // 변경 이력에 남기기 위해 수정 전 상태를 복사해둔다.

    // optional에 값이 들어있는지는 has_value()로 확인하고,
    // 실제 값을 꺼낼 때는 *를 붙이거나 .value()를 사용한다.
    if (name.has_value()) {
        (*record)["name"] = json::JsonValue(*name);
    }
    if (age.has_value()) {
        (*record)["age"] = json::JsonValue(*age);
    }
    if (email.has_value()) {
        (*record)["email"] = json::JsonValue(*email);
    }

    save();  // 바뀐 내용을 파일에 즉시 반영
    appendHistory("update", id, before, *record);
    return true;
}

std::vector<int> Database::updateRecords(const std::vector<int>& ids, const std::optional<std::string>& name,
                                          const std::optional<int>& age,
                                          const std::optional<std::string>& email) {
    ensureValidForUpdate(name, age, email);

    std::vector<int> updatedIds;
    for (int id : ids) {
        json::JsonValue* record = findMutable(id);
        if (record == nullptr || isDeleted(*record)) continue;  // 없거나 삭제된 id는 건너뛴다.

        // 이메일 중복이면 이 id 하나만 건너뛰고, 나머지 id는 계속 처리한다 (best-effort 방식).
        if (email.has_value() && emailExists(*email, id)) continue;

        json::JsonValue before = *record;

        if (name.has_value()) (*record)["name"] = json::JsonValue(*name);
        if (age.has_value()) (*record)["age"] = json::JsonValue(*age);
        if (email.has_value()) (*record)["email"] = json::JsonValue(*email);

        appendHistory("update", id, before, *record);
        updatedIds.push_back(id);
    }

    // 여러 건을 처리하는 동안 저장을 미뤄두고, 마지막에 딱 한 번만 파일에 반영한다.
    if (!updatedIds.empty()) save();
    return updatedIds;
}

// ---- Delete (soft delete) ----

bool Database::deleteRecord(int id) {
    json::JsonValue* record = findMutable(id);
    if (record == nullptr || isDeleted(*record)) return false;  // 없거나 이미 삭제된 레코드

    json::JsonValue before = *record;
    (*record)["deleted"] = json::JsonValue(true);  // 배열에서 제거하지 않고 플래그만 세운다.

    save();  // 변경된 배열을 파일에 즉시 반영
    appendHistory("delete", id, before, *record);
    return true;
}

std::vector<int> Database::deleteRecords(const std::vector<int>& ids) {
    std::vector<int> deletedIds;
    for (int id : ids) {
        json::JsonValue* record = findMutable(id);
        if (record == nullptr || isDeleted(*record)) continue;

        json::JsonValue before = *record;
        (*record)["deleted"] = json::JsonValue(true);

        appendHistory("delete", id, before, *record);
        deletedIds.push_back(id);
    }

    if (!deletedIds.empty()) save();  // 전체 처리가 끝난 뒤 단 한 번만 저장한다.
    return deletedIds;
}

bool Database::restoreRecord(int id) {
    json::JsonValue* record = findMutable(id);
    if (record == nullptr || !isDeleted(*record)) return false;  // 없거나, 삭제된 상태가 아니면 복구할 게 없다.

    json::JsonValue before = *record;
    (*record)["deleted"] = json::JsonValue(false);

    save();
    appendHistory("restore", id, before, *record);
    return true;
}
