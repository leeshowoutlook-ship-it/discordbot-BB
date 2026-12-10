cmake_minimum_required(VERSION 3.20)
project(dcbot)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(dpp CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)

add_executable(dcbot
    src/main.cpp
    src/handlers_bj.cpp
    src/handlers_roulette.cpp
    src/handlers_wolf.cpp
    src/handlers_uc.cpp
    src/handlers_hunt.cpp
    src/handlers_raid.cpp
    src/handlers_dd.cpp
    src/handlers_pet.cpp
    src/handlers_shop.cpp
    src/handlers_games.cpp
    src/handlers_adv.cpp
    src/handlers_stock.cpp
    src/handlers_maple.cpp
)
target_link_libraries(dcbot PRIVATE dpp::dpp nlohmann_json::nlohmann_json)

# 每個 .cpp 都會直接或間接 #include <dpp/dpp.h>、<nlohmann/json.hpp>、types.h，
# 每個檔案各自重新解析一次這些大型標頭是編譯慢、吃記憶體的主因。
# 預編譯標頭讓這些內容只解析一次、其餘檔案共用結果。
# helpers.h / guild_members.h / chips.h / handler_decls.h 這四個也是全部 14 個 .cpp 都會
# 直接或間接 include 到的檔案，放進 PCH 不會多觸發任何重編（本來改這幾個檔就已經是全部重編了）。
target_precompile_headers(dcbot PRIVATE
    <dpp/dpp.h>
    <nlohmann/json.hpp>
    "${CMAKE_CURRENT_SOURCE_DIR}/src/types.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/helpers.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/guild_members.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/chips.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/handler_decls.h"
)

if(MSVC)
    target_compile_options(dcbot PRIVATE /utf-8 /Zm2000 /Z7)
    target_link_options(dcbot PRIVATE /STACK:8388608 /DEBUG)
endif()

# 寵物/怪物/王的圖片都存在 assets/ 底下，每次 build 完同步複製一份到執行檔旁邊，
# 這樣程式用相對路徑「assets/xxx.png」就找得到，不用手動複製。
add_custom_command(TARGET dcbot POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/assets"
            "$<TARGET_FILE_DIR:dcbot>/assets")
