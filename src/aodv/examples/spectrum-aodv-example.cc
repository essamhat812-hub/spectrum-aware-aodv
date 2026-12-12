/*
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * Three-node Wi-Fi ad hoc experiment comparing standard and spectrum-aware AODV.
 */
#include "ns3/aodv-module.h"
#include "ns3/core-module.h"
#include "ns3/internet-module.h"
#include "ns3/mobility-module.h"
#include "ns3/netanim-module.h"
#include "ns3/network-module.h"
#include "ns3/ping-helper.h"
#include "ns3/wifi-module.h"
#include "ns3/yans-wifi-helper.h"

#include <iostream>
#include <string>

using namespace ns3;

namespace
{

struct CaseStats
{
    std::string label;
    uint32_t expectedMetric{0};
    uint32_t received{0};
    uint32_t routeMetric{0};
    uint16_t routeHops{0};
    bool routeFound{false};
};

void
ReportPing(CaseStats* stats, const Ping::PingReport& report)
{
    stats->received = report.m_received;
    std::cout << "RESULT case=" << stats->label << " transmitted=" << report.m_transmitted
              << " received=" << report.m_received << " loss_percent=" << report.m_loss
              << " average_rtt_ms=" << report.m_rttAvg << '\n';
}

void
ReportRoute(Ptr<Node> source, Ipv4Address destination, CaseStats* stats)
{
    const std::string& label = stats->label;
    Ptr<Ipv4> ipv4 = source->GetObject<Ipv4>();
    Ipv4Header header;
    header.SetDestination(destination);
    Socket::SocketErrno error;
    Ptr<Ipv4Route> route = ipv4->GetRoutingProtocol()->RouteOutput(Create<Packet>(),
                                                                  header,
                                                                  nullptr,
                                                                  error);
    if (route && route->GetGateway() != Ipv4Address::GetLoopback())
    {
        std::cout << "RESULT case=" << label << " selected_route source=N0 destination=N2"
                  << " next_hop=" << route->GetGateway() << " hops=2\n";
    }
    else
    {
        std::cout << "RESULT case=" << label << " selected_route=unavailable\n";
    }
    Ptr<aodv::RoutingProtocol> protocol =
        DynamicCast<aodv::RoutingProtocol>(ipv4->GetRoutingProtocol());
    if (protocol)
    {
        stats->routeFound = protocol->GetRouteSpectrumMetric(destination,
                                                             stats->routeMetric,
                                                             stats->routeHops);
    }
}

bool
RunCase(bool spectrumAware, bool intermediateReply = false)
{
    const std::string label = intermediateReply
                                  ? "spectrum-aware-intermediate"
                                  : (spectrumAware ? "spectrum-aware" : "original");
    std::cout << "\n=== " << label << " AODV; exactly 3 nodes ===\n";

    NodeContainer nodes;
    nodes.Create(3);
    for (uint32_t i = 0; i < nodes.GetN(); ++i)
    {
        Names::Add(label + "-N" + std::to_string(i), nodes.Get(i));
    }

    MobilityHelper mobility;
    Ptr<ListPositionAllocator> positions = CreateObject<ListPositionAllocator>();
    positions->Add(Vector(0.0, 0.0, 0.0));
    positions->Add(Vector(25.0, 0.0, 0.0));
    positions->Add(Vector(50.0, 0.0, 0.0));
    mobility.SetPositionAllocator(positions);
    mobility.SetMobilityModel("ns3::ConstantPositionMobilityModel");
    mobility.Install(nodes);

    YansWifiChannelHelper channel = YansWifiChannelHelper::Default();
    channel.AddPropagationLoss("ns3::RangePropagationLossModel",
                               "MaxRange",
                               DoubleValue(30.0));
    YansWifiPhyHelper phy;
    phy.SetChannel(channel.Create());
    WifiHelper wifi;
    wifi.SetStandard(WIFI_STANDARD_80211g);
    wifi.SetRemoteStationManager("ns3::ConstantRateWifiManager",
                                 "DataMode",
                                 StringValue("ErpOfdmRate6Mbps"),
                                 "ControlMode",
                                 StringValue("ErpOfdmRate6Mbps"));
    WifiMacHelper mac;
    mac.SetType("ns3::AdhocWifiMac");
    NetDeviceContainer devices = wifi.Install(phy, mac, nodes);

    const uint32_t metrics[] = {1000, 300, 700};
    for (uint32_t i = 0; i < nodes.GetN(); ++i)
    {
        AodvHelper aodv;
        aodv.Set("EnableSpectrumAware", BooleanValue(spectrumAware));
        aodv.Set("SpectrumMetric", UintegerValue(metrics[i]));
        aodv.Set("DestinationOnly", BooleanValue(!intermediateReply));
        InternetStackHelper stack;
        stack.SetRoutingHelper(aodv);
        stack.Install(nodes.Get(i));
        std::cout << "CONFIG case=" << label << " node=" << i << " spectrum_metric="
                  << metrics[i] << " enabled=" << spectrumAware << '\n';
    }

    Ipv4AddressHelper address;
    address.SetBase("10.0.0.0", "255.255.255.0");
    Ipv4InterfaceContainer interfaces = address.Assign(devices);
    Ipv4Address destination = interfaces.GetAddress(2);

    CaseStats stats{label, spectrumAware ? 300u : 1000u};
    PingHelper ping(destination);
    ping.SetAttribute("Count", UintegerValue(8));
    ping.SetAttribute("Interval", TimeValue(Seconds(1)));
    ping.SetAttribute("VerboseMode", EnumValue(Ping::VerboseMode::QUIET));
    ApplicationContainer application = ping.Install(nodes.Get(0));
    application.Get(0)->TraceConnectWithoutContext("Report", MakeBoundCallback(&ReportPing, &stats));
    application.Start(intermediateReply ? Seconds(4.5) : Seconds(1));
    application.Stop(intermediateReply ? Seconds(14) : Seconds(11));

    if (intermediateReply)
    {
        PingHelper warmup(destination);
        warmup.SetAttribute("Count", UintegerValue(3));
        warmup.SetAttribute("Interval", TimeValue(Seconds(1)));
        warmup.SetAttribute("VerboseMode", EnumValue(Ping::VerboseMode::QUIET));
        ApplicationContainer warmupApplication = warmup.Install(nodes.Get(1));
        warmupApplication.Start(Seconds(0.5));
        warmupApplication.Stop(Seconds(3.5));
    }

    Ptr<OutputStreamWrapper> routeStream = Create<OutputStreamWrapper>(
        "spectrum-aodv-" + label + ".routes",
        std::ios::out);
    Ipv4RoutingHelper::PrintRoutingTableAllAt(Seconds(8), routeStream);
    Simulator::Schedule(Seconds(9.1), &ReportRoute, nodes.Get(0), destination, &stats);
    AnimationInterface animation("spectrum-aodv-" + label + ".xml");
    animation.SetConstantPosition(nodes.Get(0), 0.0, 0.0);
    animation.SetConstantPosition(nodes.Get(1), 25.0, 0.0);
    animation.SetConstantPosition(nodes.Get(2), 50.0, 0.0);

    Simulator::Stop(Seconds(intermediateReply ? 15 : 12));
    Simulator::Run();

    const bool topologyOk = nodes.GetN() == 3;
    const bool routeOk = stats.routeFound && stats.routeMetric == stats.expectedMetric &&
                         stats.routeHops == 2;
    const bool deliveryOk = stats.received == 8;
    std::cout << "CHECK case=" << label << " three_nodes=" << topologyOk
              << " route_metric=" << stats.routeMetric
              << " expected_metric=" << stats.expectedMetric << " route_hops=" << stats.routeHops
              << " route_ok=" << routeOk << " delivery=" << stats.received << "/8"
              << " delivery_ok=" << deliveryOk << '\n';
    Simulator::Destroy();

    std::cout << "RESULT case=" << label << " nodes=" << nodes.GetN()
              << " routes_file=spectrum-aodv-" << label << ".routes"
              << " animation_file=spectrum-aodv-" << label << ".xml\n";
    return topologyOk && routeOk && deliveryOk;
}

} // namespace

int
main(int argc, char** argv)
{
    SeedManager::SetSeed(12345);
    LogComponentEnable("AodvRoutingProtocol", LOG_LEVEL_INFO);
    const bool originalPassed = RunCase(false);
    const bool spectrumAwarePassed = RunCase(true);
    const bool intermediateReplyPassed = RunCase(true, true);
    return originalPassed && spectrumAwarePassed && intermediateReplyPassed ? 0 : 1;
}
