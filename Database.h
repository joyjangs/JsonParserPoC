#pragma once
#include <optional>
#include <string>
#include <vector>

#include "JsonValue.h"

// Database에서 발생하는 "비즈니스 규칙" 위반을 나타내는 예외.
// (JSON 문법 자체가 잘못된 경우는 JsonParseException이고, 이건 그와는 별개로
//  "나이가 음수다", "이메일 형식이 아니다", "이미 쓰이는 이메일이다" 같은
//  값의 유효성/중복 문제를 표현한다.)
class DatabaseException : public std::runtime_error {
public:
    explicit DatabaseException(const std::string& message) : std::runtime_error(message) {}
};

// 정렬 방향
enum class SortOrder { Ascending, Descending };

// 복합 검색에서 각 조건이 필드 값을 어떤 방식으로 비교할지를 나타낸다.
enum class CompareOp {
    Contains,      // 문자열에 keyword가 포함되는지 (대소문자 무시)
    Equals,        // 문자열로 바꿨을 때 정확히 같은지 (대소문자 무시)
    GreaterEqual,  // 숫자 필드가 value 이상인지
    LessEqual      // 숫자 필드가 value 이하인지
};

// 복합 검색 조건 하나. findByConditions에 여러 개를 넘기면 모두 AND로 조합된다.
struct SearchCondition {
    std::string fieldName;
    std::string value;
    CompareOp op = CompareOp::Contains;
};

// Database 클래스는 JSON 파일 하나를 "간단한 테이블"처럼 다룬다.
//
// 파일에 저장되는 형태는 다음과 같은 모습이 될 것이다.
// {
//   "nextId": 3,
//   "records": [
//     { "id": 1, "name": "홍길동", "age": 20, "email": "hong@example.com", "deleted": false },
//     { "id": 2, "name": "김철수", "age": 25, "email": "kim@example.com", "deleted": false }
//   ]
// }
//
// - "records" : 실제 데이터(레코드)들이 들어있는 JSON 배열(array). 각 레코드는 JSON 객체(object)다.
// - "nextId"  : 다음에 새 레코드를 만들 때 사용할 id 값. id가 겹치지 않도록 계속 증가시킨다.
// - "deleted" : 소프트 삭제 여부. true면 "삭제된" 레코드로 취급해 일반 조회에서는 제외하지만,
//               배열에서 실제로 제거하지는 않아 나중에 복구할 수 있다.
//
// 모든 변경(Create/Update/Delete/Restore)은 저장(save)과 동시에 history.jsonl 파일에
// 변경 이력을 한 줄씩 남긴다.
class Database {
public:
    // 생성자에서 파일 경로를 받아둔다. 아직 파일을 읽지는 않는다.
    explicit Database(std::string filePath);

    // 파일에서 JSON을 읽어와 메모리(root_)에 올린다.
    // 파일이 없으면(처음 실행 등) 비어있는 기본 구조를 새로 만든다.
    void load();

    // 현재 메모리에 있는 데이터(root_)를 파일에 JSON 형태로 다시 써준다.
    // 저장 과정은 다음 두 단계로 이루어진다.
    //   1) 백업   : 기존 파일이 있으면 덮어쓰기 전에 ".bak"으로 복사해둔다.
    //   2) 원자적 쓰기 : 임시 파일(".tmp")에 전부 쓴 뒤, 성공했을 때만 원래 이름으로 교체(rename)한다.
    //               쓰는 도중 프로그램이 죽어도 rename 전이므로 원본 파일은 손상되지 않는다.
    void save() const;

    // ---- Create ----
    // 새 레코드를 하나 만들어 records 배열에 추가하고, 그 레코드의 id를 반환한다.
    // 저장 전에 값 자체가 올바른지(유효성 검사)와 이메일이 중복되지 않는지(중복 검사)를 확인하고,
    // 문제가 있으면 DatabaseException을 던진다. 이 함수를 호출한 뒤에는 자동으로
    // save()까지 호출해서 파일에 즉시 반영하고, 변경 이력도 함께 남긴다.
    int createRecord(const std::string& name, int age, const std::string& email);

    // ---- Read ----

    // 삭제되지 않은(살아있는) records만 모아서 반환한다 (전체 목록 조회용).
    // 값을 복사해서 반환하므로 호출한 쪽에서 내용을 바꿔도 원본에는 영향이 없다.
    json::JsonArray getAllRecords() const;

    // id로 살아있는 레코드를 하나 찾는다 (단건 조회용).
    // 찾으면 그 레코드를 가리키는 포인터를, 못 찾거나 이미 삭제된 레코드면 nullptr을 반환한다.
    const json::JsonValue* findById(int id) const;

    // 특정 필드(fieldName)의 값에 keyword가 포함된, 삭제되지 않은 레코드들을 모두 찾아서
    // "새로운 배열"로 만들어 반환한다 (검색 기능용). 대소문자는 구분하지 않는다.
    json::JsonArray findByField(const std::string& fieldName, const std::string& keyword) const;

    // 여러 조건(SearchCondition)을 모두 만족(AND)하는, 삭제되지 않은 레코드들을 찾아 반환한다.
    // 예: {"age", "20", GreaterEqual} + {"name", "길동", Contains}
    //     -> "age가 20 이상이면서 name에 '길동'이 들어간" 레코드들
    json::JsonArray findByConditions(const std::vector<SearchCondition>& conditions) const;

    // 삭제되지 않은 레코드들을 fieldName 기준으로 정렬한 새 배열을 반환한다 (원본은 변경하지 않음).
    json::JsonArray getAllRecordsSorted(const std::string& fieldName, SortOrder order) const;

    // source 배열에서 [offset, offset+limit) 구간만 잘라 새 배열로 반환한다 (페이지네이션용).
    // Database 상태와 무관한 순수 유틸리티라 static으로 둔다.
    static json::JsonArray paginate(const json::JsonArray& source, size_t offset, size_t limit);

    // 삭제된(소프트 삭제된) 레코드만 모아서 반환한다.
    json::JsonArray getDeletedRecords() const;

    // ---- Update ----

    // id로 레코드를 찾아 name/age/email 중 값이 "있는" 필드만 바꾸는 부분 수정(partial update) 함수.
    // std::optional<T>가 nullopt면 그 필드는 그대로 유지하고, 값이 있으면 그 값으로 교체한다.
    // id 자체는 수정 대상에서 제외한다(의도적으로 변경 불가). 이미 삭제된 레코드는 수정할 수 없다.
    //
    // 바꾸려는 값이 유효성 검사(나이 범위, 이메일 형식 등)를 통과하지 못하거나,
    // 이메일을 다른 레코드가 이미 쓰고 있는 값으로 바꾸려 하면 DatabaseException을 던진다.
    // 반환값: id를 찾아서 수정했으면 true, 그런 id가 없거나 이미 삭제됐으면 false.
    bool updateRecord(int id, const std::optional<std::string>& name, const std::optional<int>& age,
                       const std::optional<std::string>& email);

    // 여러 id에 동일한 변경 내용을 한 번에 적용하는 일괄 수정.
    // 각 id별로 존재 여부/삭제 여부/이메일 중복 여부를 확인해 조건을 만족하는 id만 수정하고,
    // 파일 저장(save)은 전체 처리가 끝난 뒤 단 한 번만 수행한다.
    // 반환값: 실제로 수정에 성공한 id 목록 (요청한 ids 중 일부일 수 있음).
    std::vector<int> updateRecords(const std::vector<int>& ids, const std::optional<std::string>& name,
                                    const std::optional<int>& age, const std::optional<std::string>& email);

    // ---- Delete (soft delete) ----

    // id로 레코드를 찾아 "deleted" 플래그만 true로 세워 소프트 삭제한다.
    // 배열에서 실제로 제거하지 않으므로 restoreRecord로 되돌릴 수 있다.
    // 반환값: id를 찾아서 삭제했으면 true, 그런 id가 없거나 이미 삭제됐으면 false.
    bool deleteRecord(int id);

    // 여러 id를 한 번에 소프트 삭제한다. deleteRecord와 마찬가지로 실제로는 제거하지 않는다.
    // 저장은 전체 처리가 끝난 뒤 단 한 번만 수행한다.
    // 반환값: 실제로 삭제에 성공한 id 목록.
    std::vector<int> deleteRecords(const std::vector<int>& ids);

    // 소프트 삭제된 레코드를 "deleted"를 false로 되돌려 복구한다.
    // 반환값: id를 찾았고 삭제된 상태였으면 true, 그 외에는 false.
    bool restoreRecord(int id);

private:
    std::string filePath_;
    json::JsonValue root_;  // 파일 전체 내용을 담는 최상위 JSON 객체

    // id로 레코드를 찾되, 삭제 여부와 무관하게(soft-delete된 것도 포함) 찾아서
    // 값을 바꿀 수 있는 포인터로 반환한다. update/delete/restore 내부에서 공통으로 사용한다.
    json::JsonValue* findMutable(int id);

    // email이 다른 (살아있는) 레코드에서 이미 쓰이고 있는지 확인한다.
    // excludeId로 넘긴 id는 검사에서 제외한다 (update 시 "자기 자신"과 비교하지 않기 위함).
    bool emailExists(const std::string& email, int excludeId) const;

    // record가 condition을 만족하는지 판단한다 (findByConditions에서 사용).
    bool matchesCondition(const json::JsonValue& record, const SearchCondition& condition) const;

    // action(create/update/delete/restore)이 일어났음을 history.jsonl에 한 줄 덧붙인다.
    // 이력 기록에 실패해도 CRUD 동작 자체를 막지는 않는다.
    void appendHistory(const std::string& action, int recordId, const json::JsonValue& before,
                        const json::JsonValue& after) const;
};
