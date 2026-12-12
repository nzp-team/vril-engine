#!/bin/bash
#
# Nazi Zombies: Portable
# map-boot tests
# ----
# Verifies that we can boot into all of our
# built-in maps and compare captures where supported.
#
# This is done via an emulator, and intended
# to be used via a Docker container running
# ubuntu:24.04
#
set -o errexit

PLATFORM="$1"
CONTENT_DIR="$2"
MODE="$3"
WORKING_DIR="$4"
REFERENCE_PLATFORM="$5"

source "setup/${PLATFORM}.sh"

#
# run_mapboot_test
# ---
# Kicks off our map-boot test.
#
function run_mapboot_test()
{
    print_info "Beginning map-boot test.."

    local any_map_failed="0"
    local working_dir="${WORKING_DIR}"
    local game_path="$(test_game_path)"
    local content_path="${CONTENT_DIR}/${REFERENCE_PLATFORM}${MODE:+-$MODE}"
    local captured_image=""
    local require_capture=1
    if [[ "${VRIL_PR_ENV_NO_CAPTURE:-0}" == "1" ]]; then
        require_capture=0
    else
        captured_image="$(capture_path)"
    fi
    local launch_log="${WORKING_DIR}/launch.log"
    local maps=()
    local failed_maps=()
    local failure_details=()

    for bsp in "${working_dir}"/nzportable/nzp/maps/*.bsp; do
        [[ -f "${bsp}" ]] && maps+=("${bsp}")
    done
    if [[ "${#maps[@]}" == "0" ]]; then
        print_error "No compiled maps found in [${game_path}/nzp/maps]." "1"
    fi

    for bsp in "${maps[@]}"; do
        local map_failed="0"
        local emulator_failed="0"
        local ffmpeg_failed="0"

        # Get the BSP basename so we can add it to our setup.ini.
        local pretty_bsp=$(basename "${bsp}" .bsp)

        if [[ "${pretty_bsp}" == "wahnsinn" ]]; then
            print_info "Skipping map-boot test for [${pretty_bsp}].."
            continue
        fi

        # Remove the console log.
        rm -f "${game_path}/nzp/condebug.log"
        if [[ "${require_capture}" == "1" ]]; then
            rm -f "${captured_image}"
        fi

        # Write the platform launch configuration used to load the BSP.
        write_test_setup "${pretty_bsp}"

        # Load emulator and attempt to boot map
        print_info "Loading Nazi Zombies: Portable via [${EMULATOR_BIN}] with map [${pretty_bsp}].."
        local reference_image=""
        if [[ "${require_capture}" == "1" ]]; then
            reference_image="${content_path}/${pretty_bsp}.bmp"
        fi
        local command=$(run_nzportable "${require_capture}" "${reference_image}" "${MODE}")
        echo "[${command}]"
        ${command} > "${launch_log}" 2>&1 || emulator_failed="1"

        # Validate that we were able to enter the server.
        local console_log="${game_path}/nzp/condebug.log"
        if [[ ! -f "${console_log}" ]] || ! grep -q "Server spawned." "${console_log}"; then
            map_failed="1"
        fi

        if [[ -f "${console_log}" ]]; then
            while read -r host_error; do
                echo "[ERROR]: ${host_error}"
                map_failed="1"
            done < <(grep "Host_Error" "${console_log}" || true)
        fi

        if [[ "${map_failed}" -ne "0" ]] || [[ "${emulator_failed}" -ne "0" ]]; then
            echo "[ERROR]: FAILED to spawn a server using map [${pretty_bsp}]!"
            echo "         Launcher output follows"
            echo "-----"
            cat "${launch_log}"
            echo ""
            echo "-----"
            if [[ -f "${console_log}" ]]; then
                echo "         Last 15 lines of console log follows"
                echo "-----"
                tail -n 15 "${console_log}"
                echo ""
                echo "-----"
            else
                echo "         The engine exited before creating condebug.log."
            fi
            any_map_failed="1"
            failed_maps+=("${pretty_bsp}")
            failure_details+=("- \`${pretty_bsp}\`: emulator or server startup failed")
            mkdir -p "${WORKING_DIR}/fail/map-boot"
            cp "${launch_log}" "${WORKING_DIR}/fail/map-boot/${pretty_bsp}_launcher.log" || true
            if [[ -f "${console_log}" ]]; then
                cp "${console_log}" "${WORKING_DIR}/fail/map-boot/${pretty_bsp}_console.log"
            fi
            continue
        else
            echo "[PASS]: SUCCESSFULLY spawned server using map [${pretty_bsp}]!"
        fi

        if [[ "${require_capture}" == "0" ]]; then
            continue
        fi

        if [[ ! -s "${captured_image}" ]]; then
            echo "[ERROR]: Exited without producing a screenshot for map [${pretty_bsp}]."
            echo "         This is probably a timeout."
            any_map_failed="1"
            failed_maps+=("${pretty_bsp}")
            failure_details+=("- \`${pretty_bsp}\`: timed out before producing a screenshot")
            mkdir -p "${WORKING_DIR}/fail/map-boot"
            cp "${launch_log}" "${WORKING_DIR}/fail/map-boot/${pretty_bsp}_launcher.log" || true
            cp "${console_log}" "${WORKING_DIR}/fail/map-boot/${pretty_bsp}_console.log" || true
            continue
        fi

        ffmpeg -nostdin -y -i "${content_path}/${pretty_bsp}.bmp" -i "${captured_image}" -filter_complex \
        "[0:v][1:v]psnr=stats_file=${WORKING_DIR}/psnr_stats.log[psnr_out]; \
        [0:v][1:v]blend=all_mode='difference'[diff_out]" \
        -map "[psnr_out]" -f null - \
        -map "[diff_out]" "${WORKING_DIR}/difference.png" &> "${WORKING_DIR}/ffmpeg.log" || ffmpeg_failed="1"

        if [[ "${ffmpeg_failed}" -ne "0" ]]; then
            echo "[ERROR]: ffmpeg failed to calculate PSNR of content."
            echo "         logs follow:"
            echo "----------------------------------------------------"
            cat "${WORKING_DIR}/ffmpeg.log"
            echo "----------------------------------------------------"
            any_map_failed="1"
            failed_maps+=("${pretty_bsp}")
            failure_details+=("- \`${pretty_bsp}\`: FFmpeg could not compare the capture")
            mkdir -p "${WORKING_DIR}/fail/map-boot"
            cp "${WORKING_DIR}/ffmpeg.log" "${WORKING_DIR}/fail/map-boot/${pretty_bsp}_ffmpeg.log" || true
            cp "${content_path}/${pretty_bsp}.bmp" "${WORKING_DIR}/fail/map-boot/${pretty_bsp}_source.bmp" || true
            mv "${captured_image}" "${WORKING_DIR}/fail/map-boot/${pretty_bsp}_new.bmp" || true
            continue
        fi

        local map_psnr=$(grep -o 'average:[^ ]*' "${WORKING_DIR}/ffmpeg.log" | cut -d: -f2 | head -n1)

        if [[ "$map_psnr" == "inf" ]]; then
            echo "[PASS]: Captures were identical!"
        else
            local map_psnr_int=${map_psnr%.*}

            if (( map_psnr_int >= 35 )); then
                echo "[PASS]: Got PSNR value of [${map_psnr}]"
            else
                echo "[ERROR]: PSNR value was less than [35], got [${map_psnr}]!"
                echo "         Writing comparison data to [${WORKING_DIR}/fail/map-boot]"

                mkdir -p "${WORKING_DIR}/fail/map-boot"
                cp "${content_path}/${pretty_bsp}.bmp" "${WORKING_DIR}/fail/map-boot/${pretty_bsp}_source.bmp" || true
                mv "${captured_image}" "${WORKING_DIR}/fail/map-boot/${pretty_bsp}_new.bmp" || true
                mv "${WORKING_DIR}/difference.png" "${WORKING_DIR}/fail/map-boot/${pretty_bsp}_diff.png" || true

                any_map_failed="1"
                failed_maps+=("${pretty_bsp}")
                failure_details+=("- \`${pretty_bsp}\`: image comparison was ${map_psnr} dB PSNR (minimum: 35 dB)")
            fi
        fi

        rm -rf "${WORKING_DIR}/difference.png"
        rm -rf "${captured_image}"
    done

    if [[ "${any_map_failed}" -ne "0" ]]; then
        echo ""
        echo "========================================"
        echo " MAP BOOT TEST FAILURES"
        echo "========================================"
        printf '%s\n' "${failed_maps[@]}" | sort -u
        echo "========================================"

        mkdir -p "${WORKING_DIR}/fail"
        {
            echo "## map-boot"
            echo ""
            printf '%s\n' "${failure_details[@]}"
        } > "${WORKING_DIR}/fail/summary.md"
        return 1
    else
        return 0
    fi
}

run_mapboot_test;
