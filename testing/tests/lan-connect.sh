#!/bin/bash
#
# Nazi Zombies: Portable
# LAN connection tests
# ----
# Join a Linux-hosted lobby, then host a lobby for a Linux client.
#
# This is done via an emulator, and intended
# to be used via a Docker container running
# ubuntu:24.04
#

set -o errexit

PLATFORM="$1"
MODE="$3"
WORKING_DIR="$4"

case "${PLATFORM}" in
    psp) print_info "Skipping LAN testing for PSP."; return 0 ;;
    linux|windows|ctr|ps3|ps4) ;;
    ps2|xbox|xbox360) source "${testing_dir_path}/setup/utils/lan-ethernet.sh" ;;
    *) print_info "LAN testing is unavailable for [${PLATFORM}]."; exit 0 ;;
esac

game=$(test_game_path)
peer="${WORKING_DIR}/lan-peer"
logs="${WORKING_DIR}/fail/lan-connect"
processes=()
port=$((20000 + RANDOM % 30000))
map=${LAN_TEST_MAP:-nzp_warehouse}
lan_peer_address=127.0.0.1
lan_platform_address=127.0.0.1

function stop_lan_test()
{
    stop_games
    stop_packet_capture
    if [[ -n "${lan_interface:-}" ]]; then
        stop_lan_ethernet
    fi
}

function stop_packet_capture()
{
    if [[ -n "${lan_capture_pid:-}" ]]; then
        kill "${lan_capture_pid}" 2>/dev/null || true
        wait "${lan_capture_pid}" 2>/dev/null || true
        unset lan_capture_pid
    fi
}

function stop_games()
{
    local pid running deadline=$((SECONDS + 10))

    for pid in "${processes[@]}"; do
        kill -TERM -- "-${pid}" 2>/dev/null || true
    done
    while (( SECONDS < deadline )); do
        running=0
        for pid in "${processes[@]}"; do
            if kill -0 -- "-${pid}" 2>/dev/null; then
                running=1
                break
            fi
        done
        if (( !running )); then
            break
        fi
        sleep 0.1
    done
    for pid in "${processes[@]}"; do
        kill -KILL -- "-${pid}" 2>/dev/null || true
        wait "${pid}" 2>/dev/null || true
    done
    processes=()
}

function start_game()
{
    local directory="$1" output="$2"
    shift 2
    rm -f "${directory}/nzp/condebug.log"
    (cd "${directory}" && exec setsid "$@") > "${output}" 2>&1 &
    processes+=("$!")
}

function wait_for_log()
{
    local file="$1" text="$2" deadline=$((SECONDS + TIMEOUT))
    local pid

    while (( SECONDS < deadline )); do
        if [[ -f "${file}" ]]; then
            if grep -Eq 'Host_Error|Sys_Error|File a ticket:' "${file}"; then
                return 1
            fi
            if grep -Fq "${text}" "${file}"; then
                return 0
            fi
        fi
        for pid in "${processes[@]}"; do
            kill -0 "${pid}" 2>/dev/null || return 1
        done
        sleep 1
    done
    return 1
}

function launch_platform()
{
    local mode="$1" host_port="$2" client_port="$3"
    local args='-condebug -nosound -nocdaudio +developer 1 +sv_botcount 0'
    local command
    local launcher=()

    if [[ "${PLATFORM}" == xbox360 ]]; then
        args+=' +vid_renderer headless'
    fi
    if [[ "${mode}" == host ]]; then
        printf '%s -port %s -lan-test-host %s\n' "${args}" "${host_port}" "${map}" > "${game}/setup.ini"
    elif [[ "${PLATFORM}" == linux || "${PLATFORM}" == xbox ]]; then
        printf '%s -port %s -lan-test-join broadcast\n' "${args}" "${host_port}" > "${game}/setup.ini"
    else
        printf '%s -port %s -lan-test-join %s:%s\n' "${args}" "${client_port}" "${lan_peer_address}" "${host_port}" > "${game}/setup.ini"
    fi
    case "${PLATFORM}" in
        ps2) mcopy -o -i "${WORKING_DIR}/usb.img" "${game}/setup.ini" ::/APPS/NZPORTABLE/setup.ini || return 1 ;;
        xbox360) mcopy -o -i "${xenon_work}/game.img" "${game}/setup.ini" ::/nzportable/setup.ini || return 1 ;;
    esac

    case "${PLATFORM}" in
        linux)
            launcher=(env SDL_AUDIODRIVER=dummy "./${APP_BIN}" +vid_renderer headless)
            ;;
        windows)
            launcher=(env WINEPREFIX="${WORKING_DIR}/wineprefix"
                SDL_AUDIODRIVER=dummy LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a wine "./${APP_BIN}" +vid_renderer headless)
            ;;
        *)
            command=$(run_nzportable 0 "" "${MODE}" lan) || return 1
            read -r -a launcher <<< "${command}"
            ;;
    esac
    start_game "${game}" "${logs}/platform-${mode}.log" "${launcher[@]}"
}

function launch_peer()
{
    local mode="$1" host_port="$2" client_port="$3"
    local args=(-basedir . -condebug -nosound -nocdaudio +developer 1 +sv_botcount 0 +vid_renderer headless)

    if [[ "${mode}" == host ]]; then
        args+=(-port "${host_port}" -lan-test-host "${map}")
    elif [[ "${PLATFORM}" == xbox ]]; then
        args+=(-port "${host_port}" -lan-test-join broadcast)
    else
        args+=(-port "${client_port}" -lan-test-join "${lan_platform_address}:${host_port}")
    fi
    start_game "${peer}" "${logs}/linux-${mode}.log" env SDL_AUDIODRIVER=dummy "${peer}/nzportable" "${args[@]}"
}

function run_direction()
{
    local host="$1" guest="$2" host_port="$3"
    local host_dir guest_dir log dhcp_log interface failure=""

    case "${PLATFORM}" in
        xbox) interface="${lan_interface}x" ;;
        ps2|xbox360) interface="${lan_interface}" ;;
        ps3) interface=lo ;;
    esac
    if [[ -n "${interface:-}" ]] && command -v tcpdump >/dev/null; then
        tcpdump -nn -l -i "${interface}" "udp and port ${host_port}" \
            > "${logs}/${host}-host-udp.log" 2>&1 &
        lan_capture_pid=$!
    fi

    rm -f "${peer}/nzp/condebug.log" "${game}/nzp/condebug.log"
    if [[ "${host}" == linux ]]; then
        dhcp_log="${logs}/dhcp.log"
        host_dir="${peer}"
        guest_dir="${game}"
        launch_peer host "${host_port}" "$((host_port + 1))"
    else
        dhcp_log="${logs}/dhcp-host.log"
        host_dir="${game}"
        guest_dir="${peer}"
        if ! launch_platform host "${host_port}" "$((host_port + 1))"; then
            failure="Could not launch the ${PLATFORM} host."
        fi
    fi

    if [[ -z "${failure}" ]] && wait_for_log "${host_dir}/nzp/condebug.log" "LAN test lobby ready"; then
        if [[ "${guest}" == linux ]]; then
            launch_peer client "${host_port}" "$((host_port + 1))"
        elif ! launch_platform client "${host_port}" "$((host_port + 1))"; then
            failure="Could not launch the ${PLATFORM} client."
        fi
        if [[ -z "${failure}" ]]; then
            if ! wait_for_log "${host_dir}/nzp/condebug.log" "LAN test guest joined lobby"; then
                failure="${guest} did not join the ${host} lobby."
            elif ! wait_for_log "${host_dir}/nzp/condebug.log" "CL_SignonReply: 4"; then
                failure="${host} did not complete sign-on after the lobby countdown."
            fi
        fi
        if [[ -z "${failure}" ]] && ! wait_for_log "${guest_dir}/nzp/condebug.log" "CL_SignonReply: 4"; then
            failure="${guest} did not complete sign-on to the ${host} host."
        fi
        if [[ -z "${failure}" ]] && ! wait_for_log "${host_dir}/nzp/condebug.log" "Co-op: 2/2 players ready"; then
            failure="${host} did not start the match with both players ready."
        fi
    elif [[ -z "${failure}" ]]; then
        failure="${host} did not finish starting on UDP port ${host_port}."
    fi

    stop_games
    stop_packet_capture
    cp "${host_dir}/nzp/condebug.log" "${logs}/${host}-host-console.log" 2>/dev/null || true
    cp "${guest_dir}/nzp/condebug.log" "${logs}/${guest}-client-console.log" 2>/dev/null || true
    if [[ -z "${failure}" && -s "${logs}/${host}-host-console.log" && -s "${logs}/${guest}-client-console.log" ]] &&
        ! grep -qE 'Host_Error|Sys_Error|brush models differ' \
        "${logs}/${host}-host-console.log" "${logs}/${guest}-client-console.log"; then
        echo "[PASS]: ${guest} joined the ${host} host."
        return 0
    fi

    if [[ -z "${failure}" ]]; then
        failure="${guest} joined the ${host} host, but the engine logs did not pass validation."
    fi
    printf '[ERROR]: %s\n' "${failure}" >&2
    printf -- '- %s\n' "${failure}" >> "${WORKING_DIR}/fail/summary.md"
    for log in "${logs}/${host}-host.log" "${logs}/${guest}-client.log" \
        "${logs}/${host}-host-console.log" "${logs}/${guest}-client-console.log" \
        "${logs}/${host}-host-udp.log" "${dhcp_log}"; do
        if [[ -s "${log}" ]]; then
            printf '\n%s\n' "${log##*/}" >&2
            grep -Ei 'UDP initialized|nxNetInit|trying|No Response|Bad Response|Network Error|Connection accepted|Signon|\bport [0-9]+' "${log}" >&2 || true
            tail -n 12 "${log}" >&2
        fi
    done
    return 1
}

function run_lan_test()
(
    local peer_binary="${VRIL_LINUX_PEER_BINARY:-}"
    local asset assets="${game}/nzp" failed=0

    if [[ -z "${peer_binary}" && "${PLATFORM}" == linux ]]; then
        peer_binary="${game}/${APP_BIN}"
    fi
    [[ -f "${peer_binary}" ]] || print_error "Supply a matching Linux binary in VRIL_LINUX_PEER_BINARY." 1
    if [[ "${PLATFORM}" == ps2 ]]; then
        assets="${WORKING_DIR}/nzportable/nzp"
    fi
    [[ -f "${assets}/maps/${map}.bsp" ]] || print_error "Map [${map}] is missing." 1

    mkdir -p "${peer}/nzp" "${logs}"
    printf '## lan-connect\n\n' > "${WORKING_DIR}/fail/summary.md"
    cp "${peer_binary}" "${peer}/nzportable"
    chmod +x "${peer}/nzportable"
    for asset in "${assets}"/*; do
        case "${asset##*/}" in
            data|default.cfg|nzp.rc) cp -a "${asset}" "${peer}/nzp/" ;;
            _cache|config.cfg|condebug.log|lan-connect.cfg|screenshots) ;;
            *) ln -sfn "${asset}" "${peer}/nzp/" ;;
        esac
    done

    if [[ "${PLATFORM}" == ps4 ]]; then
        enable_ps4_lan
    fi

    trap stop_lan_test EXIT
    case "${PLATFORM}" in
        ps2|xbox|xbox360) prepare_lan_ethernet "${PLATFORM}" "${logs}/dhcp.log" ;;
    esac
    if [[ "${PLATFORM}" == ps2 || "${PLATFORM}" == xbox360 ]]; then
        enable_ethernet "${lan_interface}"
    fi
    run_direction linux platform "${port}" || failed=1

    if [[ "${PLATFORM}" == ps2 || "${PLATFORM}" == xbox || "${PLATFORM}" == xbox360 ]]; then
        stop_lan_ethernet
        prepare_lan_ethernet "${PLATFORM}" "${logs}/dhcp-host.log"
    fi
    run_direction platform linux "$((port + 2))" || failed=1

    if (( failed )); then
        return 1
    fi
    rm -rf "${logs}"
    rm -f "${WORKING_DIR}/fail/summary.md"
)

run_lan_test
