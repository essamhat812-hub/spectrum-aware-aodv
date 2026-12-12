/*
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * Compare standard AODV with spectrum-aware AODV on a three-node chain.
 */
#include "ns3/aodv-module.h"
#include "ns3/core-module.h"
#include "ns3/internet-module.h"
#include "ns3/network-module.h"
#include "ns3/point-to-point-module.h"
#include "ns3/ping-helper.h"

#include <iostream>
#include <string>

using namespace ns3;

namespace
{

void
ReportSelectedRoute(Ptr<Node> source,
                    Ipv4Address destination,
                    Ipv4Address viaN1,
                    bool spectrumAware)
{
    Ptr<Ipv4> ipv4 = source->GetObject<Ipv4>();
    Ipv4Header header;
    header.SetDestination(destination);
    Socket::SocketErrno error;
    Ptr<Ipv4Route> route = ipv4->GetRoutingProtocol()->RouteOutput(Create<Packet>(),
                                                                  header,
                                                                  nullptr,
                                                                  error);

    std::cout << (spectrumAware ? "Spectrum-aware" : "Standard") << " AODV route N0 -> N2: ";
    if (!route)
    {
        std::cout << "no route available\n";
        return;
    }

    Ipv4Address gateway = route->GetGateway();
    std::cout << "next hop " << gateway;
    if (gateway == viaN1)
    {
        std::cout << " (N1)";
    }
    std::cout << ", destination " << destination << '\n';

    Ptr<OutputStreamWrapper> stream = Create<OutputStreamWrapper>(&std::cout);
    ipv4->GetRoutingProtocol()->PrintRoutingTable(stream);
}

void
RunExperiment(bool spectrumAware)
{
    const std::string label = spectrumAware ? "spectrum-aware" : "standard";
    std::cout << "\n=== " << label << " AODV run ===\n";

    NodeContainer nodes;
    nodes.Create(3);
    Names::Add(label + "-N0", nodes.Get(0));
    Names::Add(label + "-N1", nodes.Get(1));
    Names::Add(label + "-N2", nodes.Get(2));

    const uint32_t metrics[] = {1000, 900, 600};
    for (uint32_t i = 0; i < nodes.GetN(); ++i)
    {
        AodvHelper aodv;
        aodv.Set("EnableSpectrumAware", BooleanValue(spectrumAware));
        aodv.Set("SpectrumMetric", UintegerValue(metrics[i]));
        // Require the destination to answer so the RREQ metric reaches it
        // before it returns in the RREP.
        aodv.Set("DestinationOnly", BooleanValue(true));
        InternetStackHelper internet;
        internet.SetRoutingHelper(aodv);
        NodeContainer oneNode(nodes.Get(i));
        internet.Install(oneNode);
    }

    PointToPointHelper p2p;
    p2p.SetDeviceAttribute("DataRate", StringValue("5Mbps"));
    p2p.SetChannelAttribute("Delay", StringValue("1ms"));

    NetDeviceContainer n0n1 = p2p.Install(nodes.Get(0), nodes.Get(1));
    NetDeviceContainer n1n2 = p2p.Install(nodes.Get(1), nodes.Get(2));

    Ipv4AddressHelper address;
    address.SetBase("10.0.1.0", "255.255.255.0");
    Ipv4InterfaceContainer iN0N1 = address.Assign(n0n1);
    address.SetBase("10.0.2.0", "255.255.255.0");
    Ipv4InterfaceContainer iN1N2 = address.Assign(n1n2);

    const Ipv4Address destination = iN1N2.GetAddress(1);
    PingHelper ping(destination);
    ApplicationContainer application = ping.Install(nodes.Get(0));
    application.Start(Seconds(1));
    application.Stop(Seconds(9));

    Ptr<OutputStreamWrapper> routeStream = Create<OutputStreamWrapper>(
        "spectrum-aodv-" + label + ".routes",
        std::ios::out);
    Ipv4RoutingHelper::PrintRoutingTableAllAt(Seconds(6), routeStream);
    Simulator::Schedule(Seconds(6.1),
                        &ReportSelectedRoute,
                        nodes.Get(0),
                        destination,
                        iN0N1.GetAddress(1),
                        spectrumAware);

    Simulator::Stop(Seconds(10));
    Simulator::Run();
    Simulator::Destroy();

    std::cout << "Routing tables (including SpectrumMetric) written to spectrum-aodv-" << label
              << ".routes\n";
}

} // namespace

int
main()
{
    RunExperiment(true);
    RunExperiment(false);
    return 0;
}
