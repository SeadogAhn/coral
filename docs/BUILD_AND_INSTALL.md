# 빌드 및 설치 가이드 (Build & Installation)

Coral v2.0은 고정형 `Makefile`을 완전히 대체하여 **설치되는 시스템의 OS, 컴파일러, CPU 아키텍처, 외부 SDK 설치 여부를 자동으로 감지**하는 현대적 CMake(3.16+) 빌드 시스템을 사용합니다.

---

## 1. 요구 사항

| 항목 | 필수 / 선택 | 비고 |
| --- | --- | --- |
| **C++ 컴파일러** | 필수 | C++17 이상 지원 (GCC 8+, Clang 7+, AppleClang 11+, MSVC 2019+) |
| **CMake** | 필수 | 3.16 이상 (`CMakePresets.json` 사용 시 3.21 이상 권장) |
| **zlib** | 선택 (`AUTO`) | 감지 시 `gzip_compress` / `gzip_decompress` 및 `.gz` 인메모리 해제 활성화 |
| **bzip2** | 선택 (`AUTO`) | 감지 시 `bz2_compress` / `bz2_decompress` 및 `.bz2` 인메모리 해제 활성화 |
| **libcurl** | 선택 (`AUTO`) | 감지 시 `coral::file_trans` (FTP/FTPS/SFTP/HTTP/HTTPS) 모듈 활성화 |
| **Oracle OCCI** | 선택 (`AUTO`) | `ORACLE_HOME` 또는 `ORACLE_INC`/`ORACLE_LIB` 감지 시 `coral::ora_dbm` 활성화 |
| **Actian Vector IIAPI** | 선택 (`AUTO`) | `II_SYSTEM` 또는 `II_API_INC`/`II_API_LIB` 감지 시 `coral::vec_dbm` 활성화 |

---

## 2. OS별 빌드 및 설치 절차

### Linux / macOS

```bash
# 1) CMakePresets 사용 시 (권장)
cmake --preset linux-release
cmake --build --preset linux-release -j
ctest --preset linux-release --output-on-failure
sudo cmake --install build/linux-release

# 2) 직접 옵션을 지정하여 빌드할 때 (예: 호스트 CPU 네이티브 최적화 + 사용자 경로 설치)
cmake -S . -B build \
  -DCMAKE_BUILD_TYPE=Release \
  -DBUILD_SHARED_LIBS=ON \
  -DCORAL_ENABLE_LTO=ON \
  -DCORAL_ENABLE_NATIVE_OPT=ON \
  -DCMAKE_INSTALL_PREFIX=$HOME/.local
cmake --build build -j
ctest --test-dir build --output-on-failure
cmake --install build
```

### Windows (Visual Studio / PowerShell)

```powershell
cmake --preset windows-msvc-release
cmake --build --preset windows-msvc-release -j
ctest --preset windows-msvc-release --output-on-failure
cmake --install build/windows-msvc-release --config Release --prefix C:/coral
```

### 설치 제거 (Uninstall)

```bash
cmake --build build --target uninstall
```

---

## 3. CMake 빌드 옵션 전체 레퍼런스

| 옵션명 | 기본값 | 허용 값 | 설명 |
| --- | --- | --- | --- |
| `BUILD_SHARED_LIBS` | `ON` | `ON` / `OFF` | `ON`: 공유 라이브러리(`.so`/`.dylib`/`.dll`), `OFF`: 정적 라이브러리(`.a`/`.lib`) |
| `CORAL_ENABLE_LTO` | `ON` | `ON` / `OFF` | Release 빌드 시 Link-Time Optimization(IPO) 자동 활성화 |
| `CORAL_ENABLE_NATIVE_OPT` | `OFF` | `ON` / `OFF` | 설치 대상 서버 전용 빌드 시 `-march=native` / `/arch:AVX2` 적용 |
| `CORAL_BUILD_TESTS` | `ON` | `ON` / `OFF` | 단위 및 통합 테스트(`coral_tests`) 빌드 여부 |
| `CORAL_BUILD_EXAMPLES` | `ON` | `ON` / `OFF` | `examples/` 샘플 실행 파일 빌드 여부 |
| `CORAL_BUILD_DOCS` | `OFF` | `ON` / `OFF` | Doxygen 설치 시 `docs` 빌드 타겟 생성 |
| `CORAL_WITH_CURL` | `AUTO` | `AUTO` / `ON` / `OFF` | `AUTO`: 설치되어 있으면 포함, `ON`: 미설치 시 에러, `OFF`: 강제 비활성화 |
| `CORAL_WITH_ZLIB` | `AUTO` | `AUTO` / `ON` / `OFF` | zlib 압축 모듈 제어 |
| `CORAL_WITH_BZIP2` | `AUTO` | `AUTO` / `ON` / `OFF` | bzip2 압축 모듈 제어 |
| `CORAL_WITH_ORACLE` | `AUTO` | `AUTO` / `ON` / `OFF` | Oracle OCCI(`ora_dbm`) 모듈 제어 |
| `CORAL_WITH_VECTORDB` | `AUTO` | `AUTO` / `ON` / `OFF` | Actian Vector IIAPI(`vec_dbm`) 모듈 제어 |

---

## 4. 외부 프로젝트에서 Coral 사용하기

### 방법 A: 설치된 패키지 `find_package` 연동 (권장)

```cmake
cmake_minimum_required(VERSION 3.16)
project(my_app LANGUAGES CXX)

find_package(coral 2.0 REQUIRED CONFIG)

add_executable(my_app main.cpp)
target_link_libraries(my_app PRIVATE coral::coral)
```

> 설치 경로가 비표준 디렉토리(예: `$HOME/.local`)인 경우 `-DCMAKE_PREFIX_PATH=$HOME/.local`을 전달하세요.

### 방법 B: CMake `FetchContent` / `add_subdirectory` 연동

```cmake
include(FetchContent)
FetchContent_Declare(
    coral
    GIT_REPOSITORY https://github.com/your-org/coral.git
    GIT_TAG        main
)
set(CORAL_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(CORAL_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(coral)

target_link_libraries(my_app PRIVATE coral::coral)
```

### 방법 C: `pkg-config` 연동 (Linux / macOS Makefile 프로젝트)

```bash
g++ -std=c++17 main.cpp $(pkg-config --cflags --libs coral) -o my_app
```
