#pragma once
#include <optional>
#include <string>

#include "JsonValue.h"

// Database 클래스는 JSON 파일 하나를 "간단한 테이블"처럼 다룬다.
//
// 파일에 저장되는 형태는 다음과 같은 모습이 될 것이다.
// {
//   "nextId": 3,
//   "records": [
//     { "id": 1, "name": "홍길동", "age": 20, "email": "hong@example.com" },
//     { "id": 2, "name": "김철수", "age": 25, "email": "kim@example.com" }
//   ]
// }
//
// - "records" : 실제 데이터(레코드)들이 들어있는 JSON 배열(array). 각 레코드는 JSON 객체(object)다.
// - "nextId"  : 다음에 새 레코드를 만들 때 사용할 id 값. id가 겹치지 않도록 계속 증가시킨다.
class Database {
public:
    // 생성자에서 파일 경로를 받아둔다. 아직 파일을 읽지는 않는다.
    explicit Database(std::string filePath);

    // 파일에서 JSON을 읽어와 메모리(root_)에 올린다.
    // 파일이 없으면(처음 실행 등) 비어있는 기본 구조를 새로 만든다.
    void load();

    // 현재 메모리에 있는 데이터(root_)를 파일에 JSON 형태로 다시 써준다.
    void save() const;

    // ---- Create ----
    // 새 레코드를 하나 만들어 records 배열에 추가하고, 그 레코드의 id를 반환한다.
    // 이 함수를 호출한 뒤에는 자동으로 save()까지 호출해서 파일에 즉시 반영한다.
    int createRecord(const std::string& name, int age, const std::string& email);

    // ---- Read ----

    // records 배열 전체를 그대로 반환한다 (전체 목록 조회용).
    // 참조(const&)로 반환하므로 복사가 일어나지 않고, 호출한 쪽에서 내용을 바꿀 수도 없다.
    const json::JsonArray& getAllRecords() const;

    // id로 레코드를 하나 찾는다 (단건 조회용).
    // 찾으면 그 레코드를 가리키는 포인터를, 못 찾으면 nullptr을 반환한다.
    // (참조를 반환하려면 "못 찾았을 때 뭘 반환할지"가 애매해지므로,
    //  "없을 수도 있음"을 표현하기 쉬운 포인터를 사용했다.)
    const json::JsonValue* findById(int id) const;

    // 특정 필드(fieldName)의 값에 keyword가 포함된 레코드들을 모두 찾아서
    // "새로운 배열"로 만들어 반환한다 (검색 기능용).
    // 예: findByField("name", "길동") -> name에 "길동"이 들어간 레코드들
    //     findByField("age", "20")   -> age를 문자열로 바꿨을 때 "20"이 들어간 레코드들
    // 대소문자는 구분하지 않는다.
    json::JsonArray findByField(const std::string& fieldName, const std::string& keyword) const;

    // ---- Update ----

    // id로 레코드를 찾아 name/age/email 중 값이 "있는" 필드만 바꾸는 부분 수정(partial update) 함수.
    //
    // std::optional<T>는 "값이 있을 수도, 없을 수도 있는" 상태를 표현하는 타입이다.
    //   - std::nullopt (또는 값을 안 채운 optional) : "값 없음" → 이 필드는 그대로 유지
    //   - 실제 값이 들어있는 optional            : 그 값으로 필드를 교체
    // 예: updateRecord(1, "새이름", std::nullopt, std::nullopt)
    //     -> id=1 레코드의 name만 "새이름"으로 바꾸고 age/email은 그대로 둔다.
    //
    // id는 레코드를 식별하는 값이라 수정 대상에서 제외한다(의도적으로 변경 불가).
    // 반환값: id를 찾아서 수정했으면 true, 그런 id가 없으면 false.
    bool updateRecord(int id, const std::optional<std::string>& name, const std::optional<int>& age,
                       const std::optional<std::string>& email);

    // ---- Delete ----

    // id로 레코드를 찾아 records 배열에서 완전히 제거한다.
    // 삭제는 되돌릴 수 없는 작업이라, 실제로 지울지 최종 확인은 호출하는 쪽(main.cpp)의 책임으로 둔다.
    // 반환값: id를 찾아서 삭제했으면 true, 그런 id가 없으면 false.
    bool deleteRecord(int id);

private:
    std::string filePath_;
    json::JsonValue root_;  // 파일 전체 내용을 담는 최상위 JSON 객체
};
