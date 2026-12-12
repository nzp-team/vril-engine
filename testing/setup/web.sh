#!/bin/bash
#
# Nazi Zombies: Portable
# WASM test code init
# ----
# Prepares a testing environment targeting
# WASM builds.
#
# This is intended to be used via a Docker 
# container running ubuntu:24.04.
#


set -o errexit
source "nzp_utility.sh"

APP_BIN="engine.js"
TIMEOUT=240
EMULATOR_BIN="${VRIL_WEB_BROWSER:-chromium}"
testing_dir_path="${testing_dir_path:-}"
binary_path="${binary_path:-}"
working_dir="${working_dir:-}"

function begin_setup()
{
	testing_dir_path="${1}"
	binary_path="${2}"
	working_dir="${3}"
	local game_directory="${working_dir}/nzportable"

	if [[ ! -f "${binary_path}/engine.js" || ! -f "${binary_path}/engine.wasm" ]]; then
		print_error "Supply a web build directory with --binary." "1"
	fi

	mkdir -p "${game_directory}/nzp"
	cp "${binary_path}/engine.js" "${binary_path}/engine.wasm" "${game_directory}/"
	if [[ -d "${binary_path}/content/nzp" ]]; then
		rm -rf "${game_directory}/nzp"
		cp -a "${binary_path}/content/nzp" "${game_directory}/nzp"
	elif [[ -z "${ASSETS_OVERRIDE_DIRECTORY:-}" || -z "${QUAKEC_OVERRIDE_FILE:-}" ]]; then
		print_error "Supply content/nzp in the build, or both asset and QuakeC overrides." "1"
	fi
	apply_content_overrides
	[[ -f "${game_directory}/nzp/progs.dat" ]] || print_error "Missing progs.dat." "1"
	cd "${testing_dir_path}"
	print_info "Done setting up web testing (${EMULATOR_BIN})!"
}

function web_test_command()
{
	local display_command=""
	if [[ "$(uname -s)" == "Linux" ]]; then
		display_command="xvfb-run -a "
	fi
	echo "${display_command}node ${testing_dir_path}/setup/utils/$*"
}

function run_nzportable()
{
	web_test_command "run-web.cjs" "${TIMEOUT}" "${working_dir}" "${EMULATOR_BIN}"
}

function capture_path()
{
	echo "${working_dir}/nzportable/capture.bmp"
}

function write_test_setup()
{
	printf '%s\n' "$(map_boot_arguments "${1}" "${2:-1}") +vid_width 320 +vid_height 240" > "${working_dir}/nzportable/setup.ini"
}
