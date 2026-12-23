add_executable(spriteryta_cli main.cpp)
# Debug 접미사 없이 언제나 spriteryta. 패키지에는 Release 만 넣는다
set_target_properties(spriteryta_cli PROPERTIES OUTPUT_NAME spriteryta CXX_STANDARD 23)
target_link_libraries(spriteryta_cli PRIVATE Spriteryta::IO Serivexa::Json spriteryta_warnings)
