# Fixes three faults in DPF's VST3 code. Stops if the code is not as expected, for example after an update.
#   cmake -DDIR=path/to/DPF -P PatchDpf.cmake
set(FILE "${DIR}/distrho/src/DistrhoPluginVST3.cpp")
file(READ "${FILE}" code)
string(FIND "${code}" "Patched by cmake/PatchDpf.cmake" done)
if(NOT done EQUAL -1)
    return()
endif()

function(replace old new)
    string(FIND "${code}" "${old}" first)
    string(FIND "${code}" "${old}" last REVERSE)
    if(first EQUAL -1 OR NOT first EQUAL last)
        message(FATAL_ERROR "${FILE} has changed: check whether cmake/PatchDpf.cmake is still needed. Looked for:\n${old}")
    endif()
    string(REPLACE "${old}" "${new}" code "${code}")
    set(code "${code}" PARENT_SCOPE)
endfunction()

# 1. The bar and beat were worked out with whole quarter notes per bar. That divides by zero in short
#    bars such as 3/16, which crashes the host, and positions before the first bar came out wrong.
replace([[
                const double ppqPos    = std::abs(ctx->project_time_quarters);
                const int    ppqPerBar = ctx->time_sig_numerator * 4 / ctx->time_sig_denom;
                const double barBeats  = (std::fmod(ppqPos, ppqPerBar) / ppqPerBar) * ctx->time_sig_numerator;
                const double rest      =  std::fmod(barBeats, 1.0);
]] [[
                // Patched by cmake/PatchDpf.cmake
                const double ppqPerBar = ctx->time_sig_numerator * 4.0 / ctx->time_sig_denom;
                const double fullBars  = std::floor(ctx->project_time_quarters / ppqPerBar);
                const double barBeats  = (ctx->project_time_quarters - fullBars * ppqPerBar) * ctx->time_sig_denom / 4.0;
                const double fullBeats = std::floor(barBeats);
]])
replace([[
                fTimePosition.bbt.bar         = static_cast<int32_t>(ppqPos) / ppqPerBar + 1;
                fTimePosition.bbt.beat        = static_cast<int32_t>(barBeats - rest) + 1;
                fTimePosition.bbt.tick        = rest * fTimePosition.bbt.ticksPerBeat;
]] [[
                fTimePosition.bbt.bar         = static_cast<int32_t>(fullBars) + 1;
                fTimePosition.bbt.beat        = static_cast<int32_t>(fullBeats) + 1;
                fTimePosition.bbt.tick        = (barBeats - fullBeats) * fTimePosition.bbt.ticksPerBeat;
]])
replace([[

                if (ctx->project_time_quarters < 0.0)
                {
                    --fTimePosition.bbt.bar;
                    fTimePosition.bbt.beat = ctx->time_sig_numerator - fTimePosition.bbt.beat + 1;
                    fTimePosition.bbt.tick = fTimePosition.bbt.ticksPerBeat - fTimePosition.bbt.tick - 1;
                }
]] "")

# 2. A changed latency was reported to the host as the old value
replace([[
            fLastKnownLatency = latency;

]] [[
            fLastKnownLatency = latency;
            fCachedParameterValues[kVst3InternalParameterLatency] = latency;

]])

# 3. Every note was sent with the ID 0, so a host that tells notes apart by ID would mix them up.
#    -1 means "no ID".
foreach(event note_off.velocity note_on.velocity)
    replace("            event.${event} = (float)data[2] / 127.0f;\n"
            "            event.${event} = (float)data[2] / 127.0f;\n            event.NOTE.note_id = -1;\n")
    string(REPLACE ".velocity" "" note "${event}")
    string(REPLACE "event.NOTE." "event.${note}." code "${code}")
endforeach()

file(WRITE "${FILE}" "${code}")
