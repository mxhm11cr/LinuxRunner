// LinuxRunner loopback tunnel (packet tunnel app extension, own process).
//
// iOS's developer services do not accept connections an app makes to its own
// device directly. This tunnel routes one address, 10.7.0.1, and returns each
// packet to the device with source and destination exchanged, so the built-in
// JIT helper reaches them as if from another host. No other traffic enters the
// tunnel and nothing is sent to a server. LinuxRunner connects it only while
// it checks or enables JIT.
import NetworkExtension

@objc(LinuxRunnerPacketTunnelProvider)
final class PacketTunnelProvider: NEPacketTunnelProvider {
    private static let interfaceAddress = "10.7.1.1"
    private static let deviceAddress = "10.7.0.1"
    private static let hostMask = "255.255.255.255"

    override func startTunnel(options: [String: NSObject]?, completionHandler: @escaping (Error?) -> Void) {
        let ipv4 = NEIPv4Settings(addresses: [Self.interfaceAddress], subnetMasks: [Self.hostMask])
        ipv4.includedRoutes = [NEIPv4Route(destinationAddress: Self.deviceAddress, subnetMask: Self.hostMask)]
        ipv4.excludedRoutes = [.default()]
        let settings = NEPacketTunnelNetworkSettings(tunnelRemoteAddress: Self.deviceAddress)
        settings.ipv4Settings = ipv4
        setTunnelNetworkSettings(settings) { [weak self] error in
            if error == nil { self?.reflectPackets() }
            completionHandler(error)
        }
    }

    override func stopTunnel(with reason: NEProviderStopReason, completionHandler: @escaping () -> Void) {
        completionHandler()
    }

    private func reflectPackets() {
        packetFlow.readPackets { [weak self] packets, protocols in
            guard let self else { return }
            self.packetFlow.writePackets(packets.map(Self.reflected), withProtocols: protocols)
            self.reflectPackets()
        }
    }

    /// Exchanges the IPv4 source (bytes 12-15) and destination (16-19). The
    /// header and TCP/UDP checksums are sums over both, so they stay valid.
    private static func reflected(_ packet: Data) -> Data {
        guard packet.count >= 20, let first = packet.first, first >> 4 == 4 else { return packet }
        var bytes = [UInt8](packet)
        for offset in 12..<16 { bytes.swapAt(offset, offset + 4) }
        return Data(bytes)
    }
}
