#include "Database.h"

#include <algorithm>
#include <iostream>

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
    // dump(2)는 들여쓰기 2칸으로 "예쁘게" 문자열로 바꿔주는 함수이고,
    // saveFile은 그 문자열을 파일에 그대로 써준다.
    json::saveFile(filePath_, root_, 2);
}

int Database::createRecord(const std::string& name, int age, const std::string& email) {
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

    // 3) 만든 레코드를 records 배열(array) 맨 뒤에 추가한다.
    //    JSON 배열은 순서가 있는 값들의 목록이라, push_back으로 끝에 이어붙인다.
    root_["records"].push_back(newRecord);

    // 4) 다음 레코드를 위해 nextId를 하나 증가시켜 저장해둔다.
    root_["nextId"] = json::JsonValue(newId + 1);

    // 5) 지금까지의 변경 내용을 바로 파일에 반영한다.
    //    (이 프로젝트에서는 "메모리에서 바꾼 즉시 파일도 갱신"하는 단순한 방식을 쓴다.)
    save();

    std::cout << "[Create] id=" << newId << " 레코드를 추가했습니다.\n";
    return newId;
}

// ---- Read ----

const json::JsonArray& Database::getAllRecords() const {
    // root_.at("records") 는 JsonValue인데, 실제 배열 데이터를 꺼내려면
    // asArray()로 std::vector<JsonValue> 형태로 참조해서 받아야 한다.
    // load()가 항상 "records" 키를 만들어두므로 별도의 예외 처리는 필요 없다.
    return root_.at("records").asArray();
}

const json::JsonValue* Database::findById(int id) const {
    const json::JsonArray& records = root_.at("records").asArray();

    // 배열을 처음부터 끝까지 순회(선형 탐색)하면서 id가 일치하는 레코드를 찾는다.
    // 레코드 수가 매우 많아지면 느려질 수 있지만, 이 프로젝트 규모에서는 충분히 빠르다.
    for (const json::JsonValue& record : records) {
        int recordId = static_cast<int>(record.at("id").asNumber());
        if (recordId == id) {
            return &record;  // 찾았으면 그 레코드를 가리키는 포인터를 반환
        }
    }
    return nullptr;  // 끝까지 못 찾았으면 nullptr
}

json::JsonArray Database::findByField(const std::string& fieldName, const std::string& keyword) const {
    const json::JsonArray& records = root_.at("records").asArray();
    json::JsonArray result;  // 조건에 맞는 레코드들만 따로 모아 담을 새 배열

    std::string lowerKeyword = toLower(keyword);

    for (const json::JsonValue& record : records) {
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

// ---- Update ----

bool Database::updateRecord(int id, const std::optional<std::string>& name, const std::optional<int>& age,
                             const std::optional<std::string>& email) {
    // findById와 달리 여기서는 "수정"을 해야 하므로 const가 아닌 참조로 배열을 가져온다.
    // asArray()는 const 여부에 따라 두 가지 오버로드가 있는데, root_가 const가 아니므로
    // 여기서는 값을 바꿀 수 있는 버전(JsonArray&)이 호출된다.
    json::JsonArray& records = root_["records"].asArray();

    for (json::JsonValue& record : records) {
        int recordId = static_cast<int>(record.at("id").asNumber());
        if (recordId != id) continue;  // 찾는 id가 아니면 다음 레코드로

        // optional에 값이 들어있는지는 has_value()로 확인하고,
        // 실제 값을 꺼낼 때는 *를 붙이거나 .value()를 사용한다.
        if (name.has_value()) {
            record["name"] = json::JsonValue(*name);
        }
        if (age.has_value()) {
            record["age"] = json::JsonValue(*age);
        }
        if (email.has_value()) {
            record["email"] = json::JsonValue(*email);
        }

        save();  // 바뀐 내용을 파일에 즉시 반영
        return true;
    }

    return false;  // 끝까지 순회했는데 못 찾음
}

// ---- Delete ----

bool Database::deleteRecord(int id) {
    json::JsonArray& records = root_["records"].asArray();

    // JsonArray는 std::vector<JsonValue>의 별칭(alias)이라서, 표준 vector가 제공하는
    // 인덱스 기반 순회와 erase(iterator)를 그대로 사용할 수 있다.
    // (범위 기반 for문(for (auto& x : records))은 "몇 번째 원소인지" 알 수 없어서
    //  여기서는 인덱스를 직접 써서 순회한다.)
    for (size_t i = 0; i < records.size(); ++i) {
        int recordId = static_cast<int>(records[i].at("id").asNumber());
        if (recordId != id) continue;

        // records.begin() + i 는 "i번째 원소를 가리키는 반복자(iterator)"이다.
        // vector::erase는 그 위치의 원소 하나를 배열에서 완전히 제거하고,
        // 뒤에 있던 원소들을 한 칸씩 앞으로 당겨준다.
        records.erase(records.begin() + static_cast<long long>(i));

        save();  // 변경된 배열을 파일에 즉시 반영
        return true;
    }

    return false;  // 못 찾음
}
