# Audit B19 / P4-I: sim_cli must reject bad arguments with exit code 2 before simulating.
# Run with -DSIM_CLI=<path to sim_cli> -DARGS=<|-separated arguments>. A crash or any other
# exit code fails, so a test cannot pass by accident.
string(REPLACE "|" ";" cli_args "${ARGS}")
execute_process(COMMAND "${SIM_CLI}" ${cli_args}
    RESULT_VARIABLE result
    OUTPUT_VARIABLE out
    ERROR_VARIABLE err
)
if(NOT result STREQUAL "2")
    message(FATAL_ERROR
        "sim_cli ${cli_args}: expected exit 2 (bad args), got '${result}'\n${out}${err}")
endif()
if(out MATCHES "sim_cli completed")
    message(FATAL_ERROR "sim_cli ${cli_args}: rejected the arguments but still ran the simulation")
endif()
message(STATUS "sim_cli ${cli_args}: rejected (exit 2)")
