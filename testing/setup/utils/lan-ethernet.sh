#!/bin/bash

function prepare_lan_ethernet()
{
    local platform="$1"
    local log="$2"
    local interface="nzp${BASHPID}"

    command -v ip >/dev/null && command -v dnsmasq >/dev/null ||
        print_error "Ethernet LAN tests require iproute2 and dnsmasq." 1

    if [[ "${platform}" != xbox360 ]]; then
        ip link add "${interface}" type veth peer name "${interface}x" ||
            print_error "Could not create a veth pair. Run with NET_ADMIN." 1
    else
        ip tuntap add dev "${interface}" mode tap ||
            print_error "Could not create a TAP interface. Run with NET_ADMIN and /dev/net/tun." 1
    fi
    lan_interface="${interface}"

    lan_peer_address=198.19.0.1
    lan_platform_address=198.19.0.2
    ip address add "${lan_peer_address}/24" dev "${lan_interface}"
    ip link set "${lan_interface}" up

    case "${platform}" in
        ps2)
            ip address add 198.19.0.254/32 dev "${lan_interface}x"
            ip link set "${lan_interface}x" up promisc on
            ;;
        xbox)
            command -v ethtool >/dev/null || print_error "Xbox LAN tests require ethtool." 1
            # xemu captures Ethernet frames before checksum offload is resolved.
            ethtool -K "${lan_interface}" tx off ||
                print_error "Could not disable transmit checksum offload for xemu." 1
            ip link set "${lan_interface}x" up
            ip route add broadcast 255.255.255.255 dev "${lan_interface}" table local ||
                print_error "Could not route lobby broadcasts to xemu." 1
            export VRIL_XEMU_LAN_INTERFACE="${lan_interface}x"
            ;;
    esac

    # Each emulator launch can generate a different MAC address.
    : > "${log%.log}.leases"
    dnsmasq --conf-file=/dev/null --no-daemon --port=0 --dhcp-authoritative --interface="${lan_interface}" --bind-interfaces \
        --dhcp-range="${lan_platform_address},${lan_platform_address},255.255.255.0,5m" \
        --log-dhcp --dhcp-option=3 --dhcp-option=6 --dhcp-leasefile="${log%.log}.leases" \
        > "${log}" 2>&1 &
    lan_dhcp_pid=$!
    sleep 1
    if ! kill -0 "${lan_dhcp_pid}" 2>/dev/null; then
        cat "${log}" >&2
        print_error "Could not start DHCP on the emulator LAN." 1
    fi
}

function stop_lan_ethernet()
{
    if [[ -n "${lan_dhcp_pid:-}" ]]; then
        kill "${lan_dhcp_pid}" 2>/dev/null || true
        wait "${lan_dhcp_pid}" 2>/dev/null || true
        unset lan_dhcp_pid
    fi
    if [[ -n "${lan_interface:-}" ]]; then
        ip link del "${lan_interface}" 2>/dev/null || true
        unset lan_interface
    fi
}
