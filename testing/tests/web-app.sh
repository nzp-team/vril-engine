#!/bin/bash
# Copyright (C) 2026 NZ:P Team
#
# This program is free software; you can redistribute it and/or
# modify it under the terms of the GNU General Public License
# as published by the Free Software Foundation; either version 2
# of the License, or (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
#
# See the GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program; if not, write to the Free Software
# Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.

set -o errexit

PLATFORM="$1"
WORKING_DIR="$4"

function run_web_app_test()
{
    if [[ "${PLATFORM}" != "web" ]]; then
        return
    fi
    source "setup/web.sh"
    local launch_log="${WORKING_DIR}/web-app.log"
    local command
    command=$(web_test_command "test-web-app.cjs" "${working_dir}" "${binary_path}" "${EMULATOR_BIN}")
    if ${command} > "${launch_log}" 2>&1; then
        cat "${launch_log}"
        return
    fi
    cat "${launch_log}"
    mkdir -p "${WORKING_DIR}/fail/web-app"
    cp "${launch_log}" "${WORKING_DIR}/fail/web-app/launcher.log"
    printf '## web-app\n\n- Browser installation, offline, or content tests failed. See the launcher log and page capture.\n' > "${WORKING_DIR}/fail/summary.md"
    return 1
}

run_web_app_test
