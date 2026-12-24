#!/bin/bash
#
# Nazi Zombies: Portable
# LAN connection tests
# ----
# Join a Linux server, then host a game for a Linux client.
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
    linux|windows|psp|ctr|ps3|ps4) ;;
    *) print_info "LAN testing is unavailable for [${PLATFORM}]."; exit 0 ;;
esac

game=$(test_game_path)
peer="${WORKING_DIR}/lan-peer"
logs="${WORKING_DIR}/fail/lan-connect"
processes=()
port=$((20000 + RANDOM % 30000))
map=nzp_warehouse

function stop_games()
{
    local pid
    for pid in "${processes[@]}"; do
        kill -TERM -- "-${pid}" 2>/dev/null || true
    done
    for pid in "${processes[@]}"; do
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
        if [[ -f "${file}" ]] && grep -Fq "${text}" "${file}"; then
            return 0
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
    local args='-condebug -nosound -nocdaudio +sv_botcount 0'
    local command
    local launcher=()

    if [[ "${PLATFORM}" == psp ]]; then
        args+=' -lm_2 -32depth -cpu333 -user_maps -nomp3 +r_detail 0 +r_loadq3models 0'
    fi
    if [[ "${mode}" == host ]]; then
        printf '%s\n' "${args} -port ${host_port} -listen 4 +map ${map} +developer 1" > "${game}/setup.ini"
    else
        printf '%s -port %s +connect "127.0.0.1:%s" +developer 1\n' "${args}" "${client_port}" "${host_port}" > "${game}/setup.ini"
    fi

    case "${PLATFORM}" in
        linux)
            launcher=(env SDL_AUDIODRIVER=dummy "./${APP_BIN}" +vid_renderer headless)
            ;;
        windows)
            launcher=(env WINEPREFIX="${WORKING_DIR}/wineprefix"
                SDL_AUDIODRIVER=dummy LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a wine "./${APP_BIN}")
            ;;
        *)
            command=$(run_nzportable 0 "" "${MODE}")
            read -r -a launcher <<< "${command}"
            ;;
    esac
    start_game "${game}" "${logs}/platform-${mode}.log" "${launcher[@]}"
}

function launch_peer()
{
    local mode="$1" host_port="$2" client_port="$3"
    local args=(-basedir "${peer}" -condebug -nosound -nocdaudio +developer 1 +sv_botcount 0 +vid_renderer headless)

    if [[ "${mode}" == host ]]; then
        args+=(-port "${host_port}" -dedicated 4 +map "${map}")
    else
        printf 'connect "127.0.0.1:%s"\n' "${host_port}" > "${peer}/nzp/lan-connect.cfg"
        args+=(-port "${client_port}" +exec lan-connect.cfg)
    fi
    start_game "${peer}" "${logs}/linux-${mode}.log" env SDL_AUDIODRIVER=dummy "${peer}/nzportable" "${args[@]}"
}

function run_direction()
{
    local host="$1" guest="$2" host_port="$3"
    local host_dir guest_dir ready status=0

    rm -f "${peer}/nzp/condebug.log" "${game}/nzp/condebug.log"
    if [[ "${host}" == linux ]]; then
        host_dir="${peer}"
        guest_dir="${game}"
        ready="Server spawned."
        launch_peer host "${host_port}" "$((host_port + 1))"
    else
        host_dir="${game}"
        guest_dir="${peer}"
        ready="CL_EstablishConnection: connected to local"
        launch_platform host "${host_port}" "$((host_port + 1))"
    fi

    if wait_for_log "${host_dir}/nzp/condebug.log" "${ready}"; then
        if [[ "${guest}" == linux ]]; then
            launch_peer client "${host_port}" "$((host_port + 1))"
        else
            launch_platform client "${host_port}" "$((host_port + 1))"
        fi
        wait_for_log "${guest_dir}/nzp/condebug.log" "CL_SignonReply: 4" || status=1
    else
        status=1
    fi

    stop_games
    cp "${host_dir}/nzp/condebug.log" "${logs}/${host}-host-console.log" 2>/dev/null || true
    cp "${guest_dir}/nzp/condebug.log" "${logs}/${guest}-client-console.log" 2>/dev/null || true
    if (( status == 0 )) && [[ -s "${logs}/${host}-host-console.log" && -s "${logs}/${guest}-client-console.log" ]] &&
        ! grep -qE 'Host_Error|Sys_Error|brush models differ' \
        "${logs}/${host}-host-console.log" "${logs}/${guest}-client-console.log"; then
        echo "[PASS]: ${guest} joined the ${host} host."
        return 0
    fi

    echo "- ${guest} did not complete sign-on to the ${host} host." >> "${WORKING_DIR}/fail/summary.md"
    return 1
}

function run_lan_test()
(
    local peer_binary="${VRIL_LINUX_PEER_BINARY:-}"
    local asset failed=0

    if [[ -z "${peer_binary}" && "${PLATFORM}" == linux ]]; then
        peer_binary="${game}/${APP_BIN}"
    fi
    [[ -f "${peer_binary}" ]] || print_error "Supply a matching Linux binary in VRIL_LINUX_PEER_BINARY." 1
    [[ -f "${game}/nzp/maps/${map}.bsp" ]] || print_error "Map [${map}] is missing." 1

    mkdir -p "${peer}/nzp" "${logs}"
    cp "${peer_binary}" "${peer}/nzportable"
    chmod +x "${peer}/nzportable"
    for asset in "${game}"/nzp/*; do
        case "${asset##*/}" in
            data|default.cfg|nzp.rc) cp -a "${asset}" "${peer}/nzp/" ;;
            _cache|config.cfg|condebug.log|lan-connect.cfg|screenshots) ;;
            *) ln -sfn "${asset}" "${peer}/nzp/" ;;
        esac
    done

    trap stop_games EXIT
    printf '## lan-connect\n\n' > "${WORKING_DIR}/fail/summary.md"
    run_direction linux platform "${port}" || failed=1
    run_direction platform linux "$((port + 2))" || failed=1
    trap - EXIT

    if (( failed )); then
        return 1
    fi
    rm -rf "${logs}"
    rm -f "${WORKING_DIR}/fail/summary.md"
)

run_lan_test
