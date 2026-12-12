# Five-node Spectrum-Aware AODV experiment

## Topology

The simulation has exactly five nodes and six Wi-Fi ad hoc links. Each edge
uses its own isolated Yans Wi-Fi channel and radio pair, so relay-to-relay
cross-links and a direct source-to-destination link do not exist. Nodes 0, 1,
2, 3, and 4 respectively act as source, relays A/B/C, and destination.

```mermaid
graph LR
  N0[Node 0: Source] --- N1[Node 1: Relay A]
  N1 --- N4[Node 4: Destination]
  N0 --- N2[Node 2: Relay B]
  N2 --- N4
  N0 --- N3[Node 3: Relay C]
  N3 --- N4
```

The connectivity preflight used two UDP datagrams on every direct link. It
received `2,2` datagrams on all three pairs of edges; see `connectivity.log`.
The experiment uses multi-interface AODV nodes because each relay path is an
isolated Wi-Fi link pair.

## Metric and route selection

The implementation defines larger `SpectrumMetric` values as better channel
availability. `CombineSpectrumMetric()` returns the minimum of the advertised
path value and the current node's local value when spectrum-aware mode is on.
Thus, with endpoints at 1000, relay metrics 300/800/600 produce path metrics
300/800/600. AODV sequence number and hop count rules remain primary; for equal
sequence numbers and equal hop counts, spectrum-aware mode replaces a route
only when the new bottleneck metric is higher. Standard mode leaves this
tie-break disabled.

The RREQ receive trace shows the intermediate node reducing the metric to its
own availability. Node 4 then sends an RREP with each candidate value. Relay
nodes preserve that RREP metric while forwarding it. The intermediate reply
path in `SendReplyByIntermediateNode()` uses the minimum of the reverse and
forward route metrics, so it does not replace the cumulative value with a
single local metric. The source routing table and RREP receive traces contain
the selected cumulative metric.

All three candidate paths were exercised. This topology uses one source-side
interface per branch, so the requests use distinct source interface addresses;
the duplicate-RREQ cache is not the mechanism that compares these three
branches. The comparison happens as the corresponding RREPs update equal-hop
routes at the source. In the implementation, duplicate requests from the
same origin are also accepted in spectrum-aware mode when they improve the
reverse path metric without increasing hop count; standard mode retains the
normal duplicate discard behavior.

## Configuration and commands

- Wi-Fi ad hoc, 802.11g, constant 6 Mbps PHY rate; no AP or infrastructure
  router.
- UDP application flow from Node 0 to Node 4, UDP port 9000, 256-byte packets,
  128 kbps offered rate, from 2.0 to 4.5 seconds. A separate one-packet probe
  on port 9001 starts at 0.5 seconds to complete route discovery before the
  measured flow.
- Routing tables are snapshotted at 4.4 seconds. The selected source route is
  recorded at 4.5 seconds.
- FlowMonitor reports IP-layer throughput and delay. PDR and packet loss are
  calculated from its transmitted and received counts. Its `lostPackets`
  counter remained zero even when one transmitted packet was not received, so
  the report uses `tx - rx` for packet loss.

Build and preflight:

```sh
./ns3 build five-node-spectrum-aodv
./ns3 run 'five-node-spectrum-aodv --mode=connectivity'
./test.py -s routing-aodv -n --nocolor
```

Experiments (each run saved its full console and AODV trace log):

```sh
NS_LOG='AodvRoutingProtocol=info' ./ns3 run 'five-node-spectrum-aodv --mode=standard'
NS_LOG='AodvRoutingProtocol=info' ./ns3 run 'five-node-spectrum-aodv --mode=aware'
NS_LOG='AodvRoutingProtocol=info' ./ns3 run 'five-node-spectrum-aodv --mode=changed'
NS_LOG='AodvRoutingProtocol=info' ./ns3 run 'five-node-spectrum-aodv --mode=equal'
```

The captured console output was redirected to the matching `*.console.log`
files in this directory.

## Results

| Case | Relay metrics (A/B/C) | Selected source-table route | Selected metric | UDP received / sent | PDR | IP throughput | Mean delay |
|---|---:|---|---:|---:|---:|---:|---:|
| Standard AODV | 300 / 800 / 600 | N0 → N3 → N4 | 1000 (spectrum tie-break off) | 155 / 156 | 99.359% | 141.942 kbps | 1.017 ms |
| Spectrum-aware | 300 / 800 / 600 | N0 → N2 → N4 | 800 | 155 / 156 | 99.359% | 141.942 kbps | 1.016 ms |
| Changed spectrum | 900 / 200 / 500 | N0 → N1 → N4 | 900 | 156 / 156 | 100% | 142.858 kbps | 1.154 ms |
| Equal spectrum | 700 / 700 / 700 | N0 → N3 → N4 | 700 | 155 / 156 | 99.359% | 141.942 kbps | 1.017 ms |

The selected route changed from N2 to N1 when the spectrum conditions changed,
while the topology stayed fixed. This is direct evidence that the metric
affected route selection. Equal metrics left the route valid; N3 was the first
equal-metric reply retained in the final snapshot. Standard AODV selected N3
without a spectrum preference.

## Packet-trace and control-plane evidence

Each Wi-Fi frame is captured at both ends of its edge. The following counts
are the total `udp dst port 9000` matches across both endpoint captures on
each edge; divide by two for the datagram count on that edge.

| Case | Edge A (N0–N1 / N1–N4) | Edge B (N0–N2 / N2–N4) | Edge C (N0–N3 / N3–N4) | Trace interpretation |
|---|---:|---:|---:|---|
| Standard | 0 / 0 | 220 / 220 | 92 / 92 | 110 datagrams used B, 46 used C; the final route was C |
| Spectrum-aware | 0 / 0 | 310 / 310 | 2 / 2 | 155 datagrams used B; one additional C-edge datagram was observed |
| Changed spectrum | 312 / 312 | 0 / 0 | 0 / 0 | All 156 datagrams used A |
| Equal spectrum | 0 / 0 | 220 / 220 | 92 / 92 | 110 datagrams used B, 46 used C; final route was C |

The key evidence is also available as individual captures such as
`verified-spectrum-aware-edge-3-0-2.pcap` (N0–N2) and
`verified-spectrum-aware-edge-4-4-2.pcap` (N2–N4). The exact decode command is:

```sh
tcpdump -nn -r spectrum-aodv-5nodes/verified-spectrum-aware-edge-3-0-2.pcap 'udp dst port 9000'
```

Spectrum-aware logs show Node 4 receiving candidate RREQ metrics 300, 600, and
800, then sending RREPs carrying those values. Node 0 receives the RREP with
metric 800 and its route table points to `10.20.3.2` (Node 2) with two hops
and `SpectrumMetric=800`. The changed-spectrum table points to `10.20.1.2`
(Node 1), with two hops and metric 900. See the matching `*.console.log`,
`*.routes`, and `*.selection.log` files.

Actual excerpts from the final Spectrum-aware log:

```text
[node 4] AODV_TRACE node=4 type=RREQ action=receive ... metric_before=800 metric_after=800
[node 4] AODV_TRACE node=4 type=RREQ action=receive ... metric_before=300 metric_after=300
[node 4] AODV_TRACE node=4 type=RREQ action=receive ... metric_before=600 metric_after=600
[node 4] AODV_TRACE node=4 type=RREP action=send ... metric=800
[node 4] AODV_TRACE node=4 type=RREP action=send ... metric=300
[node 4] AODV_TRACE node=4 type=RREP action=send ... metric=600
[node 0] AODV_TRACE node=0 type=RREP action=receive ... hops=2 metric=800 from=10.20.3.2
SELECTED N0 -> N2 -> N4 next_hop=10.20.3.2 hops=2 route_metric=800
10.20.2.2  10.20.3.2  10.20.3.1  UP  ...  2  800
```

The changed-spectrum trace carries 200, 900, and 500 in the corresponding
RREPs; Node 0 selects `10.20.1.2` with metric 900.

The AODV info logs recorded these RREQ/RREP send events: Standard 9/6,
Spectrum-aware 9/6, changed spectrum 6/3, equal spectrum 9/6. They include
retries and interface-level transmissions, not only unique logical route
discoveries. Node 0 originated 3 distinct RREQ IDs in Standard, aware, and
equal cases, and 2 in the changed case.

## Interpretation and limitations

The experiment proves spectrum-aware selection: the aware table chose the
highest bottleneck candidate (N2, 800), and changing relay scores changed the
selected route to N1 (900). The PCAP confirms that the successful measured
aware traffic used N2, and the changed-spectrum traffic used N1. RREQ/RREP
traces confirm propagation of the metric through the route discovery and
reply.

Standard and equal-score runs showed route churn across N2 and N3 during the
measurement interval, even though their final snapshots selected N3. Thus
their final tables do not describe every packet's path. The aware run also
had one additional C-edge UDP record and one unreceived datagram; all 155
received measured datagrams used N2. These are important limits on claiming a
single stable route for every sent packet.

The spectrum values are controlled inputs to the existing prototype, not
measurements from a spectrum sensor. Separate isolated Yans channels are used
to enforce this exact graph, so the experiment evaluates routing decisions,
not shared-channel contention, realistic RF interference, or mobility. The
reported throughput and delay are therefore simulation results for this
controlled topology rather than general performance claims.
