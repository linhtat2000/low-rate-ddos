/*
 * ===================================================================
 * MÔ PHỎNG TẤN CÔNG LOW-RATE DDoS TRONG NS-3
 * ===================================================================
 *
 * TOPOLOGY MẠNG:
 *
 *     n1 (Eve - Attacker)
 *        \ 100 Mbps, 1ms delay
 *         \
 *          \             100 Mbps, 1ms delay
 *           \            |
 *            n2 ======== n3 ======== n4 (Bob - Receiver)
 *           /            |
 *          /             |
 *         /              --> 1.5 Mbps, 20ms delay (BOTTLENECK)
 *        / 100 Mbps, 1ms delay
 *     n0 (Alice - Legitimate Sender)
 *
 * VAI TRÒ CÁC NODE:
 * - n0 (Alice): Người gửi hợp pháp - gửi TCP data
 * - n1 (Eve): Kẻ tấn công - gửi UDP bursts theo chu kỳ
 * - n2, n3: Routers trung gian
 * - n4 (Bob): Người nhận - nhận cả TCP và UDP
 *
 * CHIẾN LƯỢC TẤN CÔNG:
 * - UDP burst: 250ms ON @ 12 Mbps, sau đó 750ms OFF
 * - Chu kỳ: 1 giây (synchronize với TCP RTO)
 * - Bottleneck: 1.5 Mbps với queue 50 packets
 * - Kết quả: TCP throughput giảm 70-80%
 *
 * ===================================================================
 */

#include "ns3/core-module.h"                // Module cơ bản: Time, Simulator, CommandLine
#include "ns3/network-module.h"             // Module mạng: Node, NetDevice, Channel
#include "ns3/internet-module.h"            // Module Internet: TCP/IP stack
#include "ns3/point-to-point-module.h"      // Module Point-to-Point links
#include "ns3/applications-module.h"        // Module ứng dụng: OnOff, BulkSend, PacketSink
#include "ns3/ipv4-global-routing-helper.h" // Module routing
#include "ns3/flow-monitor-module.h"        // Module theo dõi flow
#include <iomanip>                          // Để format output

using namespace ns3;

// Định nghĩa component cho logging
NS_LOG_COMPONENT_DEFINE("LowRateDDoSSimulation");

/*
 * ===================================================================
 * THAM SỐ MÔ PHỎNG
 * ===================================================================
 */

// Ports cho các ứng dụng
#define TCP_SINK_PORT 9000 // Port cho TCP traffic (legitimate)
#define UDP_SINK_PORT 9001 // Port cho UDP traffic (attack)

// Tham số tấn công Low-Rate DDoS
#define ATTACKER_RATE "12000kb/s"         // 12 Mbps - tốc độ gửi trong phase ON
#define ON_TIME 0.25                      // 250ms - thời gian gửi burst
#define BURST_PERIOD 1.0                  // 1 giây - chu kỳ lặp lại burst
#define OFF_TIME (BURST_PERIOD - ON_TIME) // 750ms - thời gian nghỉ

// Tham số người gửi hợp pháp (TCP)
#define BULK_SEND_MAX_BYTES 10485760 // 10 MB - tổng dữ liệu cần gửi
#define SENDER_START_TIME 0.75       // Bắt đầu sau 750ms (trong phase OFF đầu tiên)

// Tham số mô phỏng
#define MAX_SIMULATION_TIME 30.0 // 30 giây - thời gian mô phỏng
#define THROUGHPUT_INTERVAL 0.1  // 100ms - khoảng thời gian đo throughput

/*
 * ===================================================================
 * BIẾN TOÀN CỤC ĐỂ THEO DÕI THROUGHPUT
 * ===================================================================
 */
uint64_t lastTotalRxBytes = 0; // Tổng bytes nhận được lần đo trước

/*
 * ===================================================================
 * HÀM CALLBACK ĐỂ ĐO THROUGHPUT THEO THỜI GIAN
 * ===================================================================
 * Hàm này được gọi định kỳ mỗi THROUGHPUT_INTERVAL giây
 * để tính throughput tức thời của TCP connection
 */
void MeasureThroughput(Ptr<PacketSink> sink, Ptr<OutputStreamWrapper> stream)
{
  // Lấy tổng số bytes đã nhận được đến thời điểm hiện tại
  uint64_t currentTotalRxBytes = sink->GetTotalRx();

  // Tính số bytes nhận được trong khoảng thời gian vừa qua
  uint64_t bytesReceived = currentTotalRxBytes - lastTotalRxBytes;

  // Tính throughput trong Kbps
  // (bytes × 8 bits/byte) / (interval_seconds × 1024) = Kbps
  double throughputKbps = (bytesReceived * 8.0) / (THROUGHPUT_INTERVAL * 1024.0);

  // Ghi vào file: thời_gian throughput_Kbps
  *stream->GetStream() << std::fixed << std::setprecision(2)
                       << Simulator::Now().GetSeconds() << "\t"
                       << throughputKbps << std::endl;

  // Cập nhật giá trị cho lần đo tiếp theo
  lastTotalRxBytes = currentTotalRxBytes;

  // Lên lịch cho lần đo tiếp theo
  Simulator::Schedule(Seconds(THROUGHPUT_INTERVAL), &MeasureThroughput, sink, stream);
}

/*
 * ===================================================================
 * HÀM MAIN
 * ===================================================================
 */
int main(int argc, char *argv[])
{
  /*
   * =================================================================
   * PHẦN 1: THIẾT LẬP THAM SỐ VÀ LOGGING
   * =================================================================
   */

  // Cho phép thay đổi tham số qua command line
  CommandLine cmd;
  cmd.Parse(argc, argv);

  // Thiết lập độ phân giải thời gian là nanosecond
  Time::SetResolution(Time::NS);

  // In thông tin mô phỏng
  NS_LOG_UNCOND("\n========================================");
  NS_LOG_UNCOND("MÔ PHỎNG TẤN CÔNG LOW-RATE DDoS");
  NS_LOG_UNCOND("========================================");
  NS_LOG_UNCOND("Topology: 5 nodes");
  NS_LOG_UNCOND("  - n0: Alice (TCP sender - legitimate)");
  NS_LOG_UNCOND("  - n1: Eve (UDP attacker)");
  NS_LOG_UNCOND("  - n2, n3: Routers");
  NS_LOG_UNCOND("  - n4: Bob (receiver)");
  NS_LOG_UNCOND("");
  NS_LOG_UNCOND("Tham số tấn công:");
  NS_LOG_UNCOND("  - Tốc độ burst: " << ATTACKER_RATE << " (" << ON_TIME << "s ON, " << OFF_TIME << "s OFF)");
  NS_LOG_UNCOND("  - Chu kỳ burst: " << BURST_PERIOD << " giây");
  NS_LOG_UNCOND("  - Bottleneck: 1.5 Mbps, 40ms RTT, queue=50 packets");
  NS_LOG_UNCOND("");
  NS_LOG_UNCOND("Thời gian mô phỏng: " << MAX_SIMULATION_TIME << " giây");
  NS_LOG_UNCOND("========================================\n");

  /*
   * =================================================================
   * PHẦN 2: TẠO CÁC NODES
   * =================================================================
   */

  NS_LOG_UNCOND("Bước 1: Tạo 5 nodes...");

  NodeContainer nodes;
  nodes.Create(5); // Tạo 5 nodes: n0, n1, n2, n3, n4

  NS_LOG_UNCOND("  - Đã tạo 5 nodes thành công");

  /*
   * =================================================================
   * PHẦN 3: THIẾT LẬP TCP VARIANT
   * =================================================================
   */

  NS_LOG_UNCOND("\nBước 2: Thiết lập TCP variant (TcpNewReno)...");

  // Sử dụng TCP NewReno - một variant phổ biến của TCP
  // NewReno cải thiện xử lý fast recovery so với Reno
  Config::SetDefault("ns3::TcpL4Protocol::SocketType",
                     StringValue("ns3::TcpNewReno"));

  NS_LOG_UNCOND("  - TCP variant: TcpNewReno");

  /*
   * =================================================================
   * PHẦN 4: TẠO CÁC POINT-TO-POINT LINKS
   * =================================================================
   */

  NS_LOG_UNCOND("\nBước 3: Thiết lập Point-to-Point links...");

  // Link tốc độ cao (100 Mbps, 1ms delay) - cho các link không phải bottleneck
  PointToPointHelper fastLink;
  fastLink.SetDeviceAttribute("DataRate", StringValue("100Mbps"));
  fastLink.SetChannelAttribute("Delay", StringValue("1ms"));

  NS_LOG_UNCOND("  - Fast links: 100 Mbps, 1ms delay");

  // Link bottleneck (1.5 Mbps, 20ms delay) - đây là nút cổ chai
  PointToPointHelper bottleneckLink;
  bottleneckLink.SetDeviceAttribute("DataRate", StringValue("1.5Mbps"));
  bottleneckLink.SetChannelAttribute("Delay", StringValue("20ms"));

  // Thiết lập queue cho bottleneck - DropTail với kích thước 50 packets
  // Queue nhỏ này sẽ dễ bị đầy khi có burst → TCP packets bị drop
  bottleneckLink.SetQueue("ns3::DropTailQueue",
                          "MaxSize", StringValue("50p"));

  NS_LOG_UNCOND("  - Bottleneck link: 1.5 Mbps, 20ms delay");
  NS_LOG_UNCOND("  - Bottleneck queue: DropTailQueue, MaxSize=50 packets");

  /*
   * =================================================================
   * PHẦN 5: KẾT NỐI CÁC NODES
   * =================================================================
   */

  NS_LOG_UNCOND("\nBước 4: Kết nối các nodes...");

  // Link n0 (Alice) <-> n2 (Router) - Fast link
  NetDeviceContainer d02 = fastLink.Install(nodes.Get(0), nodes.Get(2));
  NS_LOG_UNCOND("  - Link n0-n2: 100 Mbps, 1ms");

  // Link n1 (Eve) <-> n2 (Router) - Fast link
  NetDeviceContainer d12 = fastLink.Install(nodes.Get(1), nodes.Get(2));
  NS_LOG_UNCOND("  - Link n1-n2: 100 Mbps, 1ms");

  // Link n2 (Router) <-> n3 (Router) - BOTTLENECK link
  NetDeviceContainer d23 = bottleneckLink.Install(nodes.Get(2), nodes.Get(3));
  NS_LOG_UNCOND("  - Link n2-n3: 1.5 Mbps, 20ms [BOTTLENECK]");

  // Link n3 (Router) <-> n4 (Bob) - Fast link
  NetDeviceContainer d34 = fastLink.Install(nodes.Get(3), nodes.Get(4));
  NS_LOG_UNCOND("  - Link n3-n4: 100 Mbps, 1ms");

  /*
   * =================================================================
   * PHẦN 6: CÀI ĐẶT INTERNET STACK
   * =================================================================
   */

  NS_LOG_UNCOND("\nBước 5: Cài đặt Internet Stack (TCP/IP)...");

  InternetStackHelper stack;
  stack.Install(nodes); // Cài đặt TCP/IP stack cho tất cả nodes

  NS_LOG_UNCOND("  - Đã cài đặt TCP/IP stack cho 5 nodes");

  /*
   * =================================================================
   * PHẦN 7: CẤP PHÁT ĐỊA CHỈ IP
   * =================================================================
   */

  NS_LOG_UNCOND("\nBước 6: Cấp phát địa chỉ IP...");

  // Mỗi link có một subnet riêng

  // Subnet cho link n0-n2: 10.1.1.0/24
  Ipv4AddressHelper address02;
  address02.SetBase("10.1.1.0", "255.255.255.0");
  Ipv4InterfaceContainer interfaces02 = address02.Assign(d02);
  NS_LOG_UNCOND("  - Link n0-n2: 10.1.1.0/24");
  NS_LOG_UNCOND("    * n0 (Alice): " << interfaces02.GetAddress(0));
  NS_LOG_UNCOND("    * n2 (Router): " << interfaces02.GetAddress(1));

  // Subnet cho link n1-n2: 10.1.2.0/24
  Ipv4AddressHelper address12;
  address12.SetBase("10.1.2.0", "255.255.255.0");
  Ipv4InterfaceContainer interfaces12 = address12.Assign(d12);
  NS_LOG_UNCOND("  - Link n1-n2: 10.1.2.0/24");
  NS_LOG_UNCOND("    * n1 (Eve): " << interfaces12.GetAddress(0));
  NS_LOG_UNCOND("    * n2 (Router): " << interfaces12.GetAddress(1));

  // Subnet cho link n2-n3: 10.1.3.0/24 (BOTTLENECK)
  Ipv4AddressHelper address23;
  address23.SetBase("10.1.3.0", "255.255.255.0");
  Ipv4InterfaceContainer interfaces23 = address23.Assign(d23);
  NS_LOG_UNCOND("  - Link n2-n3: 10.1.3.0/24 [BOTTLENECK]");
  NS_LOG_UNCOND("    * n2 (Router): " << interfaces23.GetAddress(0));
  NS_LOG_UNCOND("    * n3 (Router): " << interfaces23.GetAddress(1));

  // Subnet cho link n3-n4: 10.1.4.0/24
  Ipv4AddressHelper address34;
  address34.SetBase("10.1.4.0", "255.255.255.0");
  Ipv4InterfaceContainer interfaces34 = address34.Assign(d34);
  NS_LOG_UNCOND("  - Link n3-n4: 10.1.4.0/24");
  NS_LOG_UNCOND("    * n3 (Router): " << interfaces34.GetAddress(0));
  NS_LOG_UNCOND("    * n4 (Bob): " << interfaces34.GetAddress(1));

  // Lưu địa chỉ IP của Bob (receiver)
  Ipv4Address bobAddress = interfaces34.GetAddress(1);

  /*
   * =================================================================
   * PHẦN 8: THIẾT LẬP ROUTING
   * =================================================================
   */

  NS_LOG_UNCOND("\nBước 7: Thiết lập routing tables...");

  // Tự động tạo routing tables cho tất cả nodes
  Ipv4GlobalRoutingHelper::PopulateRoutingTables();

  NS_LOG_UNCOND("  - Đã tạo routing tables tự động");

  /*
   * =================================================================
   * PHẦN 9: THIẾT LẬP ỨNG DỤNG - UDP ATTACKER (EVE)
   * =================================================================
   */

  NS_LOG_UNCOND("\nBước 8: Thiết lập UDP Attacker (Eve - n1)...");

  // OnOffApplication: Ứng dụng gửi data theo pattern ON-OFF
  // ON: gửi với tốc độ constant, OFF: không gửi gì
  OnOffHelper onoff("ns3::UdpSocketFactory",
                    InetSocketAddress(bobAddress, UDP_SINK_PORT));

  // Thiết lập tốc độ gửi constant khi ON
  onoff.SetConstantRate(DataRate(ATTACKER_RATE)); // 12 Mbps

  // Thiết lập thời gian ON (250ms)
  std::ostringstream onTimeStr;
  onTimeStr << "ns3::ConstantRandomVariable[Constant=" << ON_TIME << "]";
  onoff.SetAttribute("OnTime", StringValue(onTimeStr.str()));

  // Thiết lập thời gian OFF (750ms)
  std::ostringstream offTimeStr;
  offTimeStr << "ns3::ConstantRandomVariable[Constant=" << OFF_TIME << "]";
  onoff.SetAttribute("OffTime", StringValue(offTimeStr.str()));

  // Cài đặt ứng dụng lên node Eve (n1)
  ApplicationContainer attackerApp = onoff.Install(nodes.Get(1));
  attackerApp.Start(Seconds(0.0));                // Bắt đầu ngay từ t=0
  attackerApp.Stop(Seconds(MAX_SIMULATION_TIME)); // Chạy đến hết mô phỏng

  NS_LOG_UNCOND("  - UDP OnOff Application:");
  NS_LOG_UNCOND("    * Destination: " << bobAddress << ":" << UDP_SINK_PORT);
  NS_LOG_UNCOND("    * Rate: " << ATTACKER_RATE << " (" << ON_TIME << "s ON, " << OFF_TIME << "s OFF)");
  NS_LOG_UNCOND("    * Start: 0.0s, Stop: " << MAX_SIMULATION_TIME << "s");

  /*
   * =================================================================
   * PHẦN 10: THIẾT LẬP ỨNG DỤNG - TCP SENDER (ALICE)
   * =================================================================
   */

  NS_LOG_UNCOND("\nBước 9: Thiết lập TCP Sender (Alice - n0)...");

  // BulkSendApplication: Gửi một lượng lớn data qua TCP
  // Application sẽ cố gắng gửi hết BULK_SEND_MAX_BYTES
  BulkSendHelper bulkSend("ns3::TcpSocketFactory",
                          InetSocketAddress(bobAddress, TCP_SINK_PORT));

  // Thiết lập tổng số bytes cần gửi (10 MB)
  bulkSend.SetAttribute("MaxBytes", UintegerValue(BULK_SEND_MAX_BYTES));

  // Cài đặt ứng dụng lên node Alice (n0)
  ApplicationContainer senderApp = bulkSend.Install(nodes.Get(0));
  senderApp.Start(Seconds(SENDER_START_TIME));  // Bắt đầu lúc t=0.75s
  senderApp.Stop(Seconds(MAX_SIMULATION_TIME)); // Chạy đến hết mô phỏng

  NS_LOG_UNCOND("  - TCP BulkSend Application:");
  NS_LOG_UNCOND("    * Destination: " << bobAddress << ":" << TCP_SINK_PORT);
  NS_LOG_UNCOND("    * MaxBytes: " << BULK_SEND_MAX_BYTES / 1024 / 1024 << " MB");
  NS_LOG_UNCOND("    * Start: " << SENDER_START_TIME << "s (trong OFF phase đầu tiên)");
  NS_LOG_UNCOND("    * Stop: " << MAX_SIMULATION_TIME << "s");

  /*
   * =================================================================
   * PHẦN 11: THIẾT LẬP ỨNG DỤNG - PACKET SINKS (BOB)
   * =================================================================
   */

  NS_LOG_UNCOND("\nBước 10: Thiết lập Packet Sinks (Bob - n4)...");

  // UDP PacketSink: Nhận tất cả UDP packets trên port UDP_SINK_PORT
  PacketSinkHelper udpSinkHelper("ns3::UdpSocketFactory",
                                 InetSocketAddress(Ipv4Address::GetAny(), UDP_SINK_PORT));
  ApplicationContainer udpSinkApp = udpSinkHelper.Install(nodes.Get(4));
  udpSinkApp.Start(Seconds(0.0));
  udpSinkApp.Stop(Seconds(MAX_SIMULATION_TIME));

  NS_LOG_UNCOND("  - UDP PacketSink: port " << UDP_SINK_PORT);

  // TCP PacketSink: Nhận tất cả TCP packets trên port TCP_SINK_PORT
  PacketSinkHelper tcpSinkHelper("ns3::TcpSocketFactory",
                                 InetSocketAddress(Ipv4Address::GetAny(), TCP_SINK_PORT));
  ApplicationContainer tcpSinkApp = tcpSinkHelper.Install(nodes.Get(4));
  tcpSinkApp.Start(Seconds(0.0));
  tcpSinkApp.Stop(Seconds(MAX_SIMULATION_TIME));

  NS_LOG_UNCOND("  - TCP PacketSink: port " << TCP_SINK_PORT);

  /*
   * =================================================================
   * PHẦN 12: THIẾT LẬP THEO DÕI THROUGHPUT
   * =================================================================
   */

  NS_LOG_UNCOND("\nBước 11: Thiết lập theo dõi TCP throughput...");

  // Tạo file để ghi throughput
  AsciiTraceHelper asciiTraceHelper;
  Ptr<OutputStreamWrapper> throughputStream = asciiTraceHelper.CreateFileStream("tcp-throughput.dat");

  // Ghi header vào file
  *throughputStream->GetStream() << "# Time(s)\tThroughput(Kbps)" << std::endl;

  // Lấy pointer đến TCP PacketSink application
  Ptr<PacketSink> tcpSinkPtr = DynamicCast<PacketSink>(tcpSinkApp.Get(0));

  // Lên lịch đo throughput lần đầu
  Simulator::Schedule(Seconds(THROUGHPUT_INTERVAL),
                      &MeasureThroughput, tcpSinkPtr, throughputStream);

  NS_LOG_UNCOND("  - Output file: tcp-throughput.dat");
  NS_LOG_UNCOND("  - Measurement interval: " << THROUGHPUT_INTERVAL << "s");

  /*
   * =================================================================
   * PHẦN 13: THIẾT LẬP PCAP TRACING
   * =================================================================
   */

  NS_LOG_UNCOND("\nBước 12: Thiết lập PCAP tracing...");

  // Chỉ enable PCAP cho bottleneck link (n2-n3) để xem congestion
  bottleneckLink.EnablePcap("low-rate-ddos-bottleneck", d23.Get(0), true);

  NS_LOG_UNCOND("  - PCAP file: low-rate-ddos-bottleneck-0-0.pcap (bottleneck link)");
  NS_LOG_UNCOND("  - Dùng Wireshark để phân tích: filter 'tcp.port == " << TCP_SINK_PORT
                                                                        << "' hoặc 'udp.port == " << UDP_SINK_PORT << "'");

  /*
   * =================================================================
   * PHẦN 14: THIẾT LẬP FLOW MONITOR
   * =================================================================
   */

  NS_LOG_UNCOND("\nBước 13: Thiết lập Flow Monitor...");

  FlowMonitorHelper flowMonitorHelper;
  Ptr<FlowMonitor> flowMonitor = flowMonitorHelper.InstallAll();

  NS_LOG_UNCOND("  - Flow Monitor đã được cài đặt");

  /*
   * =================================================================
   * PHẦN 15: CHẠY MÔ PHỎNG
   * =================================================================
   */

  NS_LOG_UNCOND("\n========================================");
  NS_LOG_UNCOND("BẮT ĐẦU MÔ PHỎNG...");
  NS_LOG_UNCOND("========================================");
  NS_LOG_UNCOND("Timeline:");
  NS_LOG_UNCOND("  t=0.00s : Attacker bắt đầu burst đầu tiên (250ms @ 12 Mbps)");
  NS_LOG_UNCOND("  t=0.25s : Attacker OFF (750ms)");
  NS_LOG_UNCOND("  t=0.75s : TCP sender bắt đầu gửi");
  NS_LOG_UNCOND("  t=1.00s : Attacker ON lại (burst thứ 2)");
  NS_LOG_UNCOND("  ... (chu kỳ lặp lại mỗi 1 giây)");
  NS_LOG_UNCOND("  t=" << MAX_SIMULATION_TIME << "s : Kết thúc mô phỏng");
  NS_LOG_UNCOND("\nĐang chạy... (có thể mất vài phút)\n");

  // Chạy mô phỏng
  Simulator::Stop(Seconds(MAX_SIMULATION_TIME));
  Simulator::Run();

  /*
   * =================================================================
   * PHẦN 16: PHÂN TÍCH KẾT QUẢ
   * =================================================================
   */

  NS_LOG_UNCOND("\n========================================");
  NS_LOG_UNCOND("PHÂN TÍCH KẾT QUẢ");
  NS_LOG_UNCOND("========================================");

  // Lấy thống kê từ PacketSink applications
  Ptr<PacketSink> tcpSink = DynamicCast<PacketSink>(tcpSinkApp.Get(0));
  Ptr<PacketSink> udpSink = DynamicCast<PacketSink>(udpSinkApp.Get(0));

  uint64_t tcpTotalRx = tcpSink->GetTotalRx();
  uint64_t udpTotalRx = udpSink->GetTotalRx();

  // Tính throughput trung bình
  double tcpAvgThroughputMbps = (tcpTotalRx * 8.0) / (MAX_SIMULATION_TIME - SENDER_START_TIME) / 1e6;
  double udpAvgThroughputMbps = (udpTotalRx * 8.0) / MAX_SIMULATION_TIME / 1e6;

  NS_LOG_UNCOND("\nTHỐNG KÊ TCP (LEGITIMATE TRAFFIC):");
  NS_LOG_UNCOND("  - Tổng dữ liệu nhận: " << std::fixed << std::setprecision(2)
                                          << tcpTotalRx / 1024.0 / 1024.0 << " MB");
  NS_LOG_UNCOND("  - Throughput trung bình: " << std::fixed << std::setprecision(2)
                                              << tcpAvgThroughputMbps << " Mbps");
  NS_LOG_UNCOND("  - Dữ liệu gửi (yêu cầu): " << BULK_SEND_MAX_BYTES / 1024 / 1024 << " MB");

  double tcpCompletionPercent = (double)tcpTotalRx / BULK_SEND_MAX_BYTES * 100.0;
  NS_LOG_UNCOND("  - Tỷ lệ hoàn thành: " << std::fixed << std::setprecision(1)
                                         << tcpCompletionPercent << "%");

  NS_LOG_UNCOND("\nTHỐNG KÊ UDP (ATTACK TRAFFIC):");
  NS_LOG_UNCOND("  - Tổng dữ liệu nhận: " << std::fixed << std::setprecision(2)
                                          << udpTotalRx / 1024.0 / 1024.0 << " MB");
  NS_LOG_UNCOND("  - Throughput trung bình: " << std::fixed << std::setprecision(2)
                                              << udpAvgThroughputMbps << " Mbps");

  // Phân tích Flow Monitor
  NS_LOG_UNCOND("\nTHỐNG KÊ FLOW MONITOR:");

  flowMonitor->CheckForLostPackets();
  Ptr<Ipv4FlowClassifier> classifier = DynamicCast<Ipv4FlowClassifier>(
      flowMonitorHelper.GetClassifier());
  FlowMonitor::FlowStatsContainer stats = flowMonitor->GetFlowStats();

  uint32_t tcpFlows = 0;
  uint32_t udpFlows = 0;
  uint64_t tcpPacketsDropped = 0;
  uint64_t udpPacketsDropped = 0;

  for (auto const &iter : stats)
  {
    Ipv4FlowClassifier::FiveTuple tuple = classifier->FindFlow(iter.first);

    if (tuple.destinationPort == TCP_SINK_PORT)
    {
      tcpFlows++;
      tcpPacketsDropped += iter.second.lostPackets;
    }
    else if (tuple.destinationPort == UDP_SINK_PORT)
    {
      udpFlows++;
      udpPacketsDropped += iter.second.lostPackets;
    }
  }

  NS_LOG_UNCOND("  - TCP flows: " << tcpFlows << ", Packets dropped: " << tcpPacketsDropped);
  NS_LOG_UNCOND("  - UDP flows: " << udpFlows << ", Packets dropped: " << udpPacketsDropped);

  // So sánh với lý thuyết
  double bottleneckCapacityMbps = 1.5;
  double expectedTcpThroughput = bottleneckCapacityMbps * 0.25; // Ước lượng 25% capacity

  NS_LOG_UNCOND("\nSO SÁNH VỚI LÝ THUYẾT:");
  NS_LOG_UNCOND("  - Bottleneck capacity: " << bottleneckCapacityMbps << " Mbps");
  NS_LOG_UNCOND("  - TCP throughput dự kiến (với tấn công): ~" << expectedTcpThroughput << " Mbps");
  NS_LOG_UNCOND("  - TCP throughput thực tế: " << std::fixed << std::setprecision(2)
                                               << tcpAvgThroughputMbps << " Mbps");

  double impactPercent = (1.0 - tcpAvgThroughputMbps / bottleneckCapacityMbps) * 100.0;
  NS_LOG_UNCOND("  - Tác động của DDoS: giảm ~" << std::fixed << std::setprecision(0)
                                                << impactPercent << "% capacity");

  /*
   * =================================================================
   * PHẦN 17: LƯU KẾT QUẢ FLOW MONITOR
   * =================================================================
   */

  flowMonitor->SerializeToXmlFile("low-rate-ddos-flowmon.xml", true, true);

  NS_LOG_UNCOND("\n========================================");
  NS_LOG_UNCOND("MÔ PHỎNG HOÀN TẤT!");
  NS_LOG_UNCOND("========================================");
  NS_LOG_UNCOND("\nCác file output:");
  NS_LOG_UNCOND("  1. tcp-throughput.dat - Throughput theo thời gian (dùng gnuplot để vẽ)");
  NS_LOG_UNCOND("  2. low-rate-ddos-bottleneck-0-0.pcap - PCAP file (dùng Wireshark)");
  NS_LOG_UNCOND("  3. low-rate-ddos-flowmon.xml - Flow Monitor statistics");

  NS_LOG_UNCOND("\nCách phân tích:");
  NS_LOG_UNCOND("  - Vẽ biểu đồ throughput:");
  NS_LOG_UNCOND("    gnuplot> plot 'tcp-throughput.dat' with lines title 'TCP Throughput'");
  NS_LOG_UNCOND("  - Mở PCAP trong Wireshark:");
  NS_LOG_UNCOND("    wireshark low-rate-ddos-bottleneck-0-0.pcap");
  NS_LOG_UNCOND("  - Filter TCP problems: tcp.analysis.flags");
  NS_LOG_UNCOND("  - Filter UDP bursts: udp.port == " << UDP_SINK_PORT);
  NS_LOG_UNCOND("");

  // Dọn dẹp
  Simulator::Destroy();

  return 0;
}
