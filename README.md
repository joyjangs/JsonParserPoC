# JsonPOC

외부 라이브러리 없이 C++20으로 직접 구현한 JSON 파서를 이용해, JSON 파일을 데이터 저장소로 사용하는 CRUD 콘솔 애플리케이션입니다.

## 구성

| 파일 | 역할 |
| --- | --- |
| `JsonValue.h` / `JsonValue.cpp` | JSON 값(null/bool/number/string/array/object)을 표현하는 `JsonValue` 클래스와 재귀 하강(recursive descent) 파서, 직렬화(`dump`), 파일 입출력(`parseFile`/`saveFile`) |
| `Database.h` / `Database.cpp` | `data.json` 파일을 "레코드 테이블"처럼 다루는 CRUD 로직 |
| `main.cpp` | 콘솔 메뉴 UI |

## 데이터 구조

`data.json`은 다음과 같은 구조를 갖습니다.

```json
{
  "nextId": 3,
  "records": [
    { "id": 1, "name": "홍길동", "age": 20, "email": "hong@example.com" },
    { "id": 2, "name": "김철수", "age": 25, "email": "kim@example.com" }
  ]
}
```

- `records`: 실제 데이터(레코드)가 들어있는 JSON 배열. 각 레코드는 `id`/`name`/`age`/`email` 필드를 가진 JSON 객체입니다.
- `nextId`: 다음에 새 레코드를 만들 때 부여할 id. 레코드를 추가할 때마다 1씩 증가하며, id는 한번 부여되면 수정/재사용되지 않습니다.

## 기능

- **Create**: 이름/나이/이메일을 입력받아 새 레코드를 추가하고 id를 자동 부여
- **Read**
  - 전체 목록 조회
  - id로 단건 조회
  - 특정 필드(name/age/email) 값에 키워드가 포함된 레코드 검색 (대소문자 무시)
- **Update**: id로 레코드를 찾은 뒤, 값을 입력한 필드만 부분 수정 (Enter만 누르면 기존 값 유지). id 자체는 수정 불가
- **Delete**
  - id로 직접 삭제
  - 키워드로 후보를 검색한 뒤, 그중 삭제할 id를 선택
  - 삭제 전 대상 레코드를 보여주고 `y`/`n` 최종 확인

모든 변경(Create/Update/Delete)은 즉시 `data.json`에 저장됩니다.

## 빌드

Visual Studio(또는 MSBuild)로 빌드합니다. C++20 표준을 사용하며, 한글 문자열/주석 때문에 `/utf-8` 컴파일러 옵션이 프로젝트 설정에 포함되어 있습니다.

```powershell
& "<MSBuild.exe 경로>" JsonPOC.vcxproj /p:Configuration=Debug /p:Platform=x64
```

또는 `JsonPOC.slnx`를 Visual Studio에서 열어 빌드해도 됩니다.

## 실행

```powershell
.\x64\Debug\JsonPOC.exe
```

실행 파일이 있는 위치에 `data.json`이 없으면 첫 실행 시 자동으로 빈 데이터베이스 구조를 생성합니다.
