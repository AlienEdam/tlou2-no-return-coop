"""Exercise the production gateway client through SSDP and IGD SOAP, entirely on IPv4 loopback."""
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import socket
import struct
import subprocess
import sys
import threading
import time
import xml.etree.ElementTree as ET

SERVICE = "urn:schemas-upnp-org:service:WANIPConnection:1"
ENVELOPE = "http://schemas.xmlsoap.org/soap/envelope/"


def tag(name):
    return name.rsplit("}", 1)[-1]


def envelope(body):
    return ('<?xml version="1.0"?><s:Envelope xmlns:s="' + ENVELOPE +
            '"><s:Body>' + body + '</s:Body></s:Envelope>').encode()


def run(exe, pc3=False, replacement=None, cleanup=None):
    entries, calls, errors = {}, [], []
    readbacks, writes, deletes = [], [], []
    # For each score, slots 0-2 are created here. Slots 3-4 already
    # belong to someone else, even when the label happens to match.
    def row(original, score):
        values = dict(original)
        if not score & 1:
            values["NewInternalClient"] = socket.inet_ntoa(bytes((127, 0, 0, 2)))
        if not score & 2:
            values["NewInternalPort"] = "28774"
        if not score & 4:
            values["NewEnabled"] = "0"
        if not score & 8:
            values["NewPortMappingDescription"] = "Manual"
        return values

    game, control = 29101, 29102
    lost = game if cleanup == "lost-game" else control
    events = []
    closing = []
    # Run the simulator's lease clock at the same times as the C++ driver.
    expires = {}
    closing_read = 3 if cleanup == "lease" else 2
    stopping = cleanup and (cleanup.startswith("exit") or cleanup in ("lease", "immediate"))
    base = 28771
    occupied = base + 2
    if pc3:
        for port in (28780, 28781):
            entries[port] = dict(NewInternalClient="127.0.0.2" if port == 28780 else "127.0.0.1",
                                 NewInternalPort="28772", NewEnabled="1",
                                 NewPortMappingDescription="Manual", NewLeaseDuration="0")

    class IGD(BaseHTTPRequestHandler):
        def log_message(self, *args):
            pass

        def respond(self, status, data):
            if cleanup in ("header", "close-header"):
                header = b"<s:Header/>" if cleanup == "header" else b"<s:Header></s:Header>"
                data = data.replace(b"<s:Body>", header + b"<s:Body>")
            self.send_response(status)
            self.send_header("Content-Type", 'text/xml; charset="utf-8"')
            if cleanup in ("close", "close-header"):
                self.close_connection = True
            else:
                self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)

        def slow_address(self, data):
            # Same 390-byte response and split as the slow gateway replay.
            buf = (b'HTTP/1.1 200 OK\r\nContent-Type: text/xml; charset="utf-8"\r\nConnection: close\r\n'
                   b'cOnTeNt-LeNgTh:\t%d \r\n\r\n' % len(data)) + data
            assert len(buf) == 390
            self.wfile.write(buf[:-1])
            time.sleep(1.65)
            try:
                self.wfile.write(buf[-1:])
            except ConnectionError:
                if cleanup != "stop-address":
                    raise

        def interrupted(self, data, case):
            self.send_response(200)
            if case in ("duplicate-length", "ambiguous"):
                self.send_header("Content-Length", str(len(data)))
                if case == "ambiguous":
                    case = "chunk"
            if case == "bad-xml":
                data = data[:-1]  # Correct HTTP length, incomplete envelope.
            if case.startswith("chunk"):
                self.send_header("Transfer-Encoding", "chunked")
                parts = (data[:47], data[47:])
                data = b"".join(b"%x\r\n" % len(part) + part + b"\r\n" for part in parts)
                data += {"chunk": b"0\r\n\r\n", "chunk-missing": b"", "chunk-cut": b"0\r\n"}[case]
            elif case not in ("no-length", "reset", "timeout"):
                self.send_header("Content-Length", str(len(data) + (case == "short")))
                if case == "truncated":
                    data = data[:data.index(b"<NewPortMappingDescription>")]
                elif case == "last-byte":
                    data = data[:-1]
            self.end_headers()
            self.close_connection = True
            if case == "drip":
                try:
                    for byte in data:
                        self.wfile.write(bytes([byte]))
                        time.sleep(0.04)
                except ConnectionError:
                    pass
            else:
                self.wfile.write(data)
                if case == "reset":
                    time.sleep(0.03)
                    self.connection.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack("HH", 1, 0))
                    self.connection.close()
                elif case == "timeout":
                    time.sleep(1)

        def do_GET(self):
            if self.path != "/igd.xml":
                self.send_error(404)
                return
            calls.append("description")
            device = "urn:schemas-upnp-org:device:"
            description = f"""<root xmlns="urn:schemas-upnp-org:device-1-0"><specVersion><major>1</major><minor>0</minor></specVersion>
<device><deviceType>{device}InternetGatewayDevice:1</deviceType><deviceList><device><deviceType>{device}WANDevice:1</deviceType>
<deviceList><device><deviceType>{device}WANConnectionDevice:1</deviceType><serviceList><service><serviceType>{SERVICE}</serviceType>
<serviceId>urn:upnp-org:serviceId:WANIPConn1</serviceId><controlURL>/control</controlURL><eventSubURL>/events</eventSubURL>
<SCPDURL>/wan.xml</SCPDURL></service></serviceList></device></deviceList></device></deviceList></device></root>"""
            self.respond(200, description.encode())

        def fault(self, code):
            self.respond(500, envelope('<s:Fault><faultcode>s:Client</faultcode><faultstring>UPnPError</faultstring>'
                '<detail><UPnPError xmlns="urn:schemas-upnp-org:control-1-0"><errorCode>' + str(code) +
                '</errorCode><errorDescription>Fixture</errorDescription></UPnPError></detail></s:Fault>'))

        def do_POST(self):
            try:
                assert self.path == "/control" and self.client_address[0] == "127.0.0.1"
                size = int(self.headers["Content-Length"])
                assert 0 < size <= 8192
                action = list(ET.fromstring(self.rfile.read(size)).find(f"{{{ENVELOPE}}}Body"))[0]
                name = tag(action.tag)
                assert self.headers["SOAPAction"].strip('"') == SERVICE + "#" + name
                args = {tag(e.tag): e.text or "" for e in action}
                calls.append(name)
                values = {}
                if name == "GetExternalIPAddress":
                    if cleanup in ("slow-address", "stop-address"):
                        ip = socket.inet_ntoa(bytes((8, 8, 8, 8)))  # SOAP field only.
                        self.slow_address(envelope(f'<u:{name}Response xmlns:u="{SERVICE}"><NewExternalIPAddress>'
                                                   f'{ip}</NewExternalIPAddress></u:{name}Response>'))
                        return
                    values = {"NewExternalIPAddress": "203.0.113.101"}
                elif name == "GetGenericPortMappingEntry":
                    index = int(args["NewPortMappingIndex"])
                    if replacement == "restored":
                        assert index == 0
                        self.fault(713)
                        return
                    assert len(readbacks) == 7 and index in (0, 1, 2)
                    values = dict(entries[base + 4], NewExternalPort=str(base + 4),
                                  NewProtocol="TCP" if index == 0 else "UDP",
                                  NewRemoteHost="127.0.0.2" if index == 1 else "")
                else:
                    port = int(args["NewExternalPort"])
                    assert args["NewProtocol"] == "UDP" and not args["NewRemoteHost"]
                    if name == "GetSpecificPortMappingEntry":
                        events.append(("read", port))
                        if port not in entries:
                            self.fault(714)
                            return
                        values = dict(entries[port])
                        if cleanup:
                            readbacks.append(port)
                            if stopping and readbacks.count(port) == closing_read and not closing:
                                closing.append(time.monotonic())
                            if port == control and readbacks.count(port) >= closing_read:
                                if cleanup.startswith("route-") and readbacks.count(port) == 2:
                                    values.update(NewPortMappingDescription="Other", NewLeaseDuration="0")
                                if cleanup == "route-omitted" and readbacks.count(port) <= 4:
                                    del values["NewPortMappingDescription"]
                                if cleanup == "exit-fault" and readbacks.count(port) == closing_read:
                                    self.fault(501)
                                    return
                                if cleanup in ("exit-omitted", "exit-duplicate", "exit-missing-lease"):
                                    if cleanup == "exit-omitted":
                                        del values["NewPortMappingDescription"]
                                    elif cleanup == "exit-missing-lease":
                                        del values["NewLeaseDuration"]
                                    else:
                                        values["NewPortMappingDescription"] = "</NewPortMappingDescription><NewPortMappingDescription>"
                                if cleanup == "exit-manual":
                                    entries[port].update(NewPortMappingDescription="Manual", NewLeaseDuration="0")
                                    values = dict(entries[port])
                            if cleanup == "lease" and readbacks.count(port) >= closing_read:
                                # Drop both exit reads. The router must retire each lease by itself.
                                self.close_connection = True
                                return
                            if port == control and readbacks.count(port) == 1:
                                if cleanup == "one-blank":
                                    values["NewPortMappingDescription"] = ""
                                if cleanup in ("cancel", "renew"):
                                    entries[port].update(NewPortMappingDescription="Manual", NewLeaseDuration="0")
                                if cleanup == "lost-retry":
                                    self.close_connection = True
                                    return
                        elif replacement and port == 29101:
                            readbacks.append(port)
                            if len(readbacks) == 2:
                                # Replace the lost entry before the next check. The
                                # enumeration case even copies the former label.
                                if replacement != "restored":
                                    entries[port]["NewPortMappingDescription"] = "Manual"
                                entries[port]["NewLeaseDuration"] = "0"
                                self.fault(401 if replacement == "restored" else 714)
                                return
                        elif pc3 and 29000 <= port < 29080:
                            score, slot = divmod(port - 29000, 5)
                            if slot == 0:
                                # Restore the original fields after readback. Once
                                # lost, a record must stay lost even on a later match.
                                if port not in readbacks:
                                    readbacks.append(port)
                                    values = row(values, score)
                            else:
                                values = row(values, score)
                        elif pc3 and port in range(28776, 28780):
                            assert values["NewInternalPort"] == str(28772 + port % 2)
                            assert values["NewEnabled"] == "1"
                            values["NewPortMappingDescription"] = "Router label"
                            readbacks.append(port)
                        elif port == base + 4 and len(readbacks) < 9:
                            readbacks.append(port)
                            trial = len(readbacks)
                            if trial == 2:
                                values["NewEnabled"] = "0"
                            elif trial == 3:
                                values["NewInternalPort"] = str(base + 3)
                            elif trial == 4:
                                values["NewInternalClient"] = "127.0.0.2"
                            elif trial == 5:
                                values["NewPortMappingDescription"] = "OTHER"
                            elif trial in (6, 7):
                                self.fault(714 if trial == 6 else 401)
                                return
                            elif trial == 8:
                                values["NewLeaseDuration"] = "?"

                    elif name == "AddPortMapping":
                        assert args["NewInternalClient"] == "127.0.0.1"
                        assert args["NewEnabled"] == "1" and args["NewLeaseDuration"] == "600"
                        writes.append(port)
                        events.append(("add", port))
                        if cleanup == "finite-refused":
                            self.fault(725)
                            return
                        if cleanup == "lease":
                            now = 0 if writes.count(port) == 1 else 300
                            expires[port] = now + int(args["NewLeaseDuration"])
                        if port == occupied:
                            self.fault(718)
                            return
                        expected = {base + 1: base + 1, base + 3: base + 1, base + 4: base + 2}
                        if pc3:
                            expected = {p: 28772 + p % 2 for p in (28776, 28777, 28778, 28779, 28782)}
                        if replacement or cleanup:
                            expected = {game: game, control: control}
                        if pc3 and 29000 <= port < 29080:
                            expected = {port: 28772}
                        # The attempt at the next base may also meet the existing reservation on its first port.
                        assert int(args["NewInternalPort"]) == expected[port]
                        entries[port] = {key: args[key] for key in ("NewInternalPort", "NewInternalClient",
                                                                    "NewEnabled", "NewPortMappingDescription", "NewLeaseDuration")}
                        if cleanup:
                            if cleanup in ("cancel", "renew", "exit", "immediate", "lost-rewrite"):
                                entries[port]["NewPortMappingDescription"] = "Router " + str(port)
                            if cleanup == "blank" or cleanup.startswith("exit-"):
                                entries[port]["NewPortMappingDescription"] = ""
                            if cleanup == "refused" and port == control:
                                entries[port].update(NewPortMappingDescription="Manual", NewLeaseDuration="0")
                                self.fault(501)
                                return
                            if cleanup.startswith("lost-") and port == lost:
                                if cleanup == "lost-missing":
                                    del entries[port]
                                if cleanup == "lost-other":
                                    entries[port]["NewInternalPort"] = "29103"
                                # Fail after applying the write, before sending any HTTP response.
                                self.close_connection = True
                                return
                        if pc3 and 29000 <= port < 29080 and (port - 29000) % 5 == 0:
                            for slot in (3, 4):
                                entries[port + slot] = row(entries[port], (port - 29000) // 5)
                        if pc3 and port == 28782:
                            entries[port]["NewInternalClient"] = "127.0.0.2"
                    elif name == "DeletePortMapping":
                        assert port in entries and port != occupied
                        if cleanup:
                            assert events[-1] == ("read", port)
                            assert entries[port]["NewLeaseDuration"] != "0"
                        deletes.append(port)
                        events.append(("delete", port))
                        if cleanup == "stuck" and port == control and deletes.count(port) <= 3:
                            pass  # Three acknowledgements with the forward still in place.
                        else:
                            del entries[port]
                    else:
                        raise AssertionError(name)
                xml = "".join(f"<{k}>{v}</{k}>" for k, v in values.items())
                data = envelope(f'<u:{name}Response xmlns:u="{SERVICE}">{xml}</u:{name}Response>')
                if cleanup == "existing" and name == "GetExternalIPAddress":
                    self.interrupted(data, "last-byte")
                    return
                if cleanup and name == "GetSpecificPortMappingEntry" and port == control:
                    if cleanup == "existing":
                        self.interrupted(data, "truncated")
                        return
                    if cleanup.startswith("route-") and 2 <= readbacks.count(port) <= 4:
                        self.interrupted(data, cleanup.removeprefix("route-"))
                        return
                if (cleanup and name == "GetSpecificPortMappingEntry" and port == control and
                        readbacks.count(port) >= closing_read and cleanup.removeprefix("exit-") in
                        ("chunk", "chunk-missing", "chunk-cut", "truncated", "last-byte", "no-length",
                         "reset", "timeout", "drip", "manual", "bad-xml")):
                    self.interrupted(data, "truncated" if cleanup == "exit-manual" else cleanup.removeprefix("exit-"))
                else:
                    self.respond(200, data)
            except Exception as exc:
                errors.append(repr(exc))
                self.fault(501)

    with ThreadingHTTPServer(("127.0.0.1", 0), IGD) as http, socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as ssdp:
        ssdp.bind(("127.0.0.1", 0))
        ssdp.settimeout(10)
        url = f"http://127.0.0.1:{http.server_port}/igd.xml"

        def discover():
            try:
                data, peer = ssdp.recvfrom(2048)
                assert peer[0] == "127.0.0.1" and data.startswith(b"M-SEARCH * HTTP/1.1\r\n")
                assert b"urn:schemas-upnp-org:device:InternetGatewayDevice:1" in data
                calls.append("SSDP")
                ssdp.sendto(f"HTTP/1.1 200 OK\r\nLOCATION: {url}\r\n\r\n".encode(), peer)
            except Exception as exc:
                errors.append(repr(exc))

        server = threading.Thread(target=http.serve_forever, args=(0.05,), daemon=True)
        if cleanup == "existing":
            entries[control] = dict(NewInternalClient=ssdp.getsockname()[0], NewInternalPort=str(control),
                                    NewEnabled="1", NewPortMappingDescription="Manual", NewLeaseDuration="0")
        discovery = threading.Thread(target=discover, daemon=True)
        server.start()
        discovery.start()
        try:
            mode = replacement or ("internet-igd-pc3" if pc3 else "internet-igd-loopback")
            if cleanup:
                mode = "cleanup-" + cleanup
            subprocess.run([exe, mode, str(ssdp.getsockname()[1])], check=True, timeout=20)
        finally:
            http.shutdown()
            server.join(3)
            discovery.join(11)
    assert not errors, errors
    if cleanup == "stop-address":
        assert calls == ["SSDP", "description", "GetExternalIPAddress"] and not entries
        return
    if cleanup == "existing":
        assert writes == deletes == [game] and list(entries) == [control] and readbacks.count(control) == 2
        return
    if cleanup and cleanup.startswith("route-"):
        assert readbacks.count(control) == 5 and writes == deletes == [game, control] and not entries
        return
    if cleanup == "finite-refused":
        assert writes == [game] and not deletes and not entries
        return
    if stopping:
        assert "GetGenericPortMappingEntry" not in calls
        if cleanup != "immediate":
            assert time.monotonic() - closing[0] < 2.0
            assert readbacks.count(game) == closing_read
            assert readbacks.count(control) == closing_read + (cleanup == "exit-fault")
        if cleanup == "lease":
            assert writes == [game, control] * 2 and not deletes and sorted(entries) == [game, control]
            assert all(expires[p] == 900 for p in entries)
            for now, expected in ((600, 2), (899, 2), (900, 0)):
                assert sum(now < expires[p] for p in entries) == expected
            return
        if cleanup.startswith("exit-"):
            safe = cleanup in ("exit-chunk", "exit-fault", "exit-no-length")
            assert writes == [game, control] and deletes == ([game, control] if safe else [game])
            assert sorted(entries) == ([] if safe else [control])
            if cleanup == "exit-manual":
                assert entries[control]["NewPortMappingDescription"] == "Manual" and entries[control]["NewLeaseDuration"] == "0"
            return
    if cleanup:
        kept = cleanup in ("cancel", "renew", "one-blank", "lost-other", "refused")
        assert set(entries) == ({control} if kept else set()), (cleanup, sorted(entries))
        assert writes == [game] + ([] if cleanup == "lost-game" else [control]) + ([game] if cleanup == "renew" else [])
        assert deletes.count(game) == 1
        assert deletes.count(control) == (4 if cleanup == "stuck" else int(not kept and cleanup not in ("lost-game", "lost-missing")))
        if cleanup.startswith("lost-"):
            after = events[events.index(("add", lost)) + 1:]
            assert next(event for event in after if event[1] == lost) == ("read", lost)
        for idx, (action, port) in enumerate(events):
            if action == "delete" and cleanup not in ("exit", "immediate"):
                assert events[idx + 1] == ("read", port)
        print("Router cleanup", cleanup, "writes", writes, "deletes", deletes, "remaining", sorted(entries))
        return
    if replacement:
        assert set(entries) == {29101} and entries[29101]["NewLeaseDuration"] == "0"
        assert writes == [29101, 29102] + ([] if replacement == "cancel" else [29102])
        assert deletes == [29102] and len(readbacks) == (3 if replacement == "cancel" else 4)
        return
    if pc3:
        assert {p for p in entries if p < 29000} == {28780, 28781, 28782}
        assert [p for p in writes if p < 29000] == [28776, 28777] * 2 + [28778, 28779] * 2 + [28782]
        assert [readbacks.count(p) for p in range(28776, 28780)] == [4, 4, 3, 3]
        assert deletes[:4] == list(range(28776, 28780))
        print("PASS r804 PC3 six 7/15 readbacks, four rewritten forwards renewed and all four deleted")
        for score in range(16):
            p = 29000 + 5 * score
            assert readbacks.count(p) == 1
            assert [writes.count(p + i) for i in range(5)] == [1, 1 + (score in (7, 15)), 1, 0, 0], score
        # Score 7 in slot 0 changes labels on the second read. Slots 1 and 2 stay stable.
        assert deletes[4:] == [29036, 29037, 29075, 29076, 29077], deletes
        print("PASS r804 all 16 gateway scores with independent readback, tracked and untracked renewal and cancel")
        return
    # Control lost ownership during the simulated mismatches. Gameplay
    # and the first partial pair still have exact, current Add records.
    assert set(entries) == {base + 4} and calls[:3] == ["SSDP", "description", "GetExternalIPAddress"]
    assert calls.count("AddPortMapping") == 5 and deletes == [base + 1, base + 3], calls
    assert len(readbacks) == 9 and calls.count("GetGenericPortMappingEntry") == 3
    print("PASS r741 both readbacks, wrong client, port, rewritten description, disabled, missing, generic fallback and unknown lease")
    print("PASS r270 loopback SSDP discovery, IGD SOAP mapping conflict, external address and owned deletion")


if __name__ == "__main__":
    run(sys.argv[1])
    run(sys.argv[1], pc3=True)
    for case in ("manual", "cancel", "restored"):
        run(sys.argv[1], replacement=case)
    print("PASS r804 missing via specific or generic lookup, manual replacement, renewal, cancel and copied label")
    for case in ("exit", "immediate", "blank", "one-blank", "cancel", "renew", "stuck", "refused"):
        run(sys.argv[1], cleanup=case)
    print("PASS r804 Cancel, stopped worker, stable blank, changed labels, refused Add and verified deletion retries")
    for case in ("chunk", "chunk-missing", "chunk-cut", "truncated", "last-byte", "no-length", "drip",
                 "manual", "bad-xml", "omitted", "duplicate", "missing-lease", "fault"):
        run(sys.argv[1], cleanup="exit-" + case)
    print("PASS r804 bounded exit without listing, transient fault, complete framing, required fields and interrupted replacement")
    for case in ("finite-refused", "lease"):
        run(sys.argv[1], cleanup=case)
    print("PASS r804 finite lease refusal, both renewals and natural expiry after lost exit reads")
    for case in ("lost-game", "lost-control", "lost-rewrite", "lost-retry", "lost-missing", "lost-other"):
        run(sys.argv[1], cleanup=case)
    print("PASS r804 lost Add acknowledgement on either listener, rewritten label, failed lookup, missing and foreign rules")
    for case in ("slow-address", "stop-address", "header", "close", "close-header"):
        run(sys.argv[1], cleanup=case)
    print("PASS r804 delayed address at 1650 ms, interruptible stop, empty SOAP headers and orderly close")
    for case in ("existing", "route-short", "route-truncated", "route-omitted", "route-chunk-missing",
                 "route-last-byte", "route-duplicate-length", "route-ambiguous", "route-reset", "exit-reset", "exit-timeout"):
        run(sys.argv[1], cleanup=case)
    print("PASS r804 incomplete replies can supply a route without changing ownership, renewing or deleting")
