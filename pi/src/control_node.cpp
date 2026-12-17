#include "ball_pit_assist/manual_control.hpp"
#include "serial_io.hpp"
#include "serial_record.h"
#include "sonar_reader.h"
#include <rclcpp/rclcpp.hpp>
#include <sensor_msgs/msg/range.hpp>
#include <geometry_msgs/msg/twist_stamped.hpp>
#include <nav2_msgs/msg/collision_monitor_state.hpp>
#include <nav2_msgs/srv/manage_lifecycle_nodes.hpp>
#include <lifecycle_msgs/srv/get_state.hpp>
#include <tf2_ros/buffer.hpp>
#include <tf2_ros/transform_listener.hpp>
#include <random>
#include <set>
#include <filesystem>

namespace pit {
using namespace std::chrono_literals;
using Twist = geometry_msgs::msg::TwistStamped;
using Event = nav2_msgs::msg::CollisionMonitorState;
using Range = sensor_msgs::msg::Range;
using Manage = nav2_msgs::srv::ManageLifecycleNodes;
using State = lifecycle_msgs::srv::GetState;
static uint64_t microsNow() {
  return std::chrono::duration_cast<std::chrono::microseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}
static uint32_t ms() {
  return microsNow() / 1000;
}
static uint32_t nonce() {
  static std::random_device random;
  return random() | 1u;
}

struct Device {
  Port port;
  std::string path, role;
  uint32_t id = 0, seq = 0, last = 0;
  bool active = false;
  wire::Lines lines;
  bool reply(uint32_t number, const char *op) {
    char line[wire::capacity];
    auto size = wire::encode(line, role.c_str(), id, number, op);
    return port.send(line, size);
  }
  void reset() {
    port.closePort();
    lines = {};
    active = false;
    id = 0;
    last = ms();
  }
  bool connect(uint32_t t) {
    if (!port.connected() && t - last >= 200) {
      last = t;
      if (!port.openPort(path))
        return false;
    }
    if (!port.connected())
      return false;
    if (!active && (!id || t - last >= 200)) {
      last = t;
      id = nonce();
      seq = 1;
      if (!reply(seq, "hello"))
        reset();
    }
    return port.connected();
  }
};

class Control : public rclcpp::Node {
  Device relay, reader;
  Port motor;
  std::string motorPath;
  std::vector<std::string> frames;
  std::unique_ptr<Lookup> lookup;
  std::unique_ptr<Manual> drive;
  hover::FeedbackParser parser;
  rclcpp::Publisher<Twist>::SharedPtr request;
  rclcpp::Publisher<Range>::SharedPtr sonar[2][2];
  rclcpp::Subscription<Twist>::SharedPtr checked;
  rclcpp::Subscription<Event>::SharedPtr state;
  rclcpp::TimerBase::SharedPtr timer, monitorTimer;
  // Only static mounting transforms live here. Sensor time jumps flush
  // Nav2's observation cache, but must not lose latched mounting data.
  tf2_ros::Buffer tf{std::make_shared<rclcpp::Clock>(RCL_STEADY_TIME)};
  tf2_ros::TransformListener listener{tf};
  rclcpp::AsyncParametersClient::SharedPtr parameters;
  rclcpp::Client<State>::SharedPtr lifecycle;
  rclcpp::Client<Manage>::SharedPtr manager;
  std::vector<std::string> names;
  uint32_t configAt = 0, activeAt = 0, epoch = 0;
  bool configured = false, active = false, recovering = false, configurationChanged = false;
  uint32_t drained = 0, firstByte = 0, lastPoll = 0, relayAt = 0, lastOpen = 0, pct = DEFAULT_MAX_PCT;
  bool partial = false, waiting = false;
  int sensor = 0, missed = 0;
  uint64_t lastWrite = 0, lastRequest = 0, lastClock = 0;
  int64_t lastStamp = 0, rosTime = 0;

public:
  Control() : Node("assist", rclcpp::NodeOptions().automatically_declare_parameters_from_overrides(true)) {
    auto number = [this](const char *n) { return get_parameter(n).as_double(); };
    auto path = [this](const char *n) { return get_parameter(n).as_string(); };
    Profile p;
    p.track = number("track");
    p.nose = number("nose");
    p.rear = number("rear");
    p.half = number("half_width");
    p.margin = number("margin_m");
    p.delay = number("response_s");
    p.closing = number("closing_mps");
    frames = get_parameter("frames").as_string_array();
    auto poses = get_parameter("poses").as_double_array();
    if (frames.size() != 2 || frames[0] == frames[1] || poses.size() != 6 ||
        !(p.half > 0 && p.rear < 0 && p.nose > 0))
      throw std::runtime_error("invalid geometry");
    for (int i : {0, 1}) {
      p.sensors[i] = {poses[i * 3], poses[i * 3 + 1], poses[i * 3 + 2]};
      for (int j : {0, 1})
        sonar[i][j] = create_publisher<Range>(
            std::string(j ? "/manual/filtered_" : "/manual/raw_") + frames[i], rclcpp::SensorDataQoS());
    }
    std::ifstream samples(path("samples"));
    lookup = std::make_unique<Lookup>(samples, p);
    drive = std::make_unique<Manual>(*lookup);
    relay.role = "relay";
    relay.path = path("relay");
    reader.role = "sonar";
    reader.path = path("sonar");
    motorPath = path("motor");
    std::set<std::filesystem::path> devices;
    for (auto &d : {relay.path, reader.path, motorPath})
      devices.insert(std::filesystem::weakly_canonical(d));
    if (devices.size() != 3)
      throw std::runtime_error("serial ports must be distinct");
    request = create_publisher<Twist>("/manual/request", 10);
    checked = create_subscription<Twist>("/manual/checked", 10, [this](const Twist &m) {
      auto &v = m.twist;
      if (v.angular.x || v.angular.y || v.linear.y || v.linear.z) {
        drive->cancel("Invalid_axis");
        return;
      }
      drive->checked(ms(), rclcpp::Time(m.header.stamp).nanoseconds(), {v.linear.x, v.angular.z});
    });
    state = create_subscription<Event>("/manual/state", 10, [this](const Event &e) {
      if (e.action_type == Event::STOP && e.polygon_name == "InnerStop")
        drive->innerStop(ms());
      if (e.action_type == Event::STOP && e.polygon_name == "invalid source")
        drive->cancel("Source_expired");
    });
    for (auto &name : list_parameters({"expected"}, 20).names)
      names.push_back(name.substr(9));
    parameters = std::make_shared<rclcpp::AsyncParametersClient>(this, "monitor");
    lifecycle = create_client<State>("/monitor/get_state");
    manager = create_client<Manage>("/manager/manage_nodes");
    monitorTimer = create_wall_timer(250ms, [this] { verify(); });
    timer = create_wall_timer(1ms, [this] { service(); });
  }

private:
  bool transforms() {
    try {
      for (int i : {0, 1}) {
        auto actual = tf.lookupTransform("base_link", frames[i], tf2::TimePointZero).transform;
        auto p = lookup->profile.sensors[i];
        auto &q = actual.rotation;
        if (!(hypot(actual.translation.x - p.x, actual.translation.y - p.y) < 1e-6 &&
              fabs(actual.translation.z) < 1e-6 && hypot(q.x, q.y) < 1e-6 &&
              fabs(fabs(q.z * sin(p.angle / 2) + q.w * cos(p.angle / 2)) - 1) < 1e-6))
          return false;
      }
    } catch (const tf2::TransformException &) {
      return false;
    }
    return true;
  }
  void verify() {
    if (recovering || !lifecycle->service_is_ready() || !parameters->service_is_ready()) {
      configured = active = false;
      return;
    }
    auto generation = epoch;
    lifecycle->async_send_request(std::make_shared<State::Request>(),
                                  [this, generation](rclcpp::Client<State>::SharedFuture f) {
                                    if (epoch != generation)
                                      return;
                                    active = f.get()->current_state.id == 3;
                                    activeAt = ms();
                                  });
    parameters->get_parameters(names, [this, generation](auto f) {
      if (epoch != generation)
        return;
      const auto &values = f.get();
      configured = false;
      if (values.empty() || values.size() != names.size() || count_publishers("/tf_static") < 2 ||
          !transforms() || count_publishers("/manual/checked") != 1 || count_publishers("/manual/state") != 1)
        return;
      for (size_t i = 0; i < values.size(); i++) {
        if (values[i].get_parameter_value() != get_parameter("expected." + names[i]).get_parameter_value()) {
          configurationChanged = true;
          RCLCPP_ERROR_THROTTLE(get_logger(), *get_clock(), 3000, "Monitor mismatch: %s", names[i].c_str());
          return;
        }
      }
      configAt = ms();
      configured = true;
    });
  }
  void manage(uint8_t command) {
    auto msg = std::make_shared<Manage::Request>();
    msg->command = command;
    manager->async_send_request(msg, [this, command](rclcpp::Client<Manage>::SharedFuture f) {
      if (!f.get()->success)
        return;
      if (command == Manage::Request::RESET)
        manage(Manage::Request::STARTUP);
      else {
        recovering = false;
        for (int i : {0, 1})
          drive->fault(i);
      }
    });
  }
  void clockCheck(uint64_t current) {
    int64_t ros = now().nanoseconds();
    if (lastClock && rosTime &&
        (ros < rosTime || llabs(ros - rosTime - int64_t((current - lastClock) * 1000)) > 50000000)) {
      configured = active = false;
      ++epoch;
      for (int i : {0, 1})
        drive->fault(i);
      waiting = false;
      if (!recovering) {
        recovering = true;
        manage(Manage::Request::RESET);
      }
    }
    lastClock = current;
    rosTime = ros;
  }
  bool readerReply(wire::Record &r, uint32_t t) {
    if (r.id != reader.id)
      return true;
    if (!reader.active) {
      if (r.seq == 1 && r.is("sonar", reader.id, "ready", 0))
        reader.active = true;
      return reader.active;
    }
    if (!waiting || r.seq != reader.seq)
      return true;
    waiting = false;
    uint32_t id, width;
    missed = 0;
    if (t - lastPoll >= 80 || !r.get(0, id) || id != unsigned(sensor) || !r.get(1, width) ||
        !((r.is("sonar", reader.id, "DISTANCE", 2) && classify(width) == DISTANCE) ||
          (r.is("sonar", reader.id, "NO_ECHO", 2) && classify(width) == NO_ECHO))) {
      drive->fault(sensor);
      return true;
    }
    Observation raw{lastPoll, now().nanoseconds(), classify(width) == DISTANCE ? width * .0001715 : INFINITY};
    drive->reading(sensor, raw, t);
    for (int filtered : {0, 1}) {
      auto o = filtered ? drive->sonar[sensor].selected() : raw;
      Range msg;
      msg.header.frame_id = frames[sensor];
      msg.header.stamp = rclcpp::Time(o.stamp);
      msg.radiation_type = Range::ULTRASOUND;
      msg.field_of_view = lookup->profile.beam;
      msg.min_range = .02;
      msg.max_range = 4.;
      msg.range = o.range;
      sonar[sensor][filtered]->publish(msg);
    }
    return true;
  }
  void drainMotor() {
    motor.discard();
    parser = {};
    partial = false;
    drained = ms();
  }
  bool relayReply(wire::Record &r, uint32_t t) {
    if (r.id != relay.id)
      return true;
    uint32_t id, limit;
    if (!relay.active) {
      if (r.seq != 1 || !r.is("relay", relay.id, "ready", 2) || !r.get(0, id) || !r.get(1, limit) ||
          limit < MIN_MAX_PCT || limit > 100)
        return false;
      drive->driverChanged(id);
      drive->update = false;
      relay.active = true;
      relayAt = t;
      pct = limit;
      return true;
    }
    if (r.seq != ++relay.seq || strcmp(r.role, "relay"))
      return false;
    relayAt = t;
    if (r.is("relay", relay.id, "driver", 1) && r.get(0, id))
      drive->driverChanged(id);
    else if (r.is("relay", relay.id, "max", 1) && r.get(0, limit) && limit >= MIN_MAX_PCT && limit <= 100)
      pct = limit;
    else if (r.is("relay", relay.id, "fw", 1) && r.get(0, id) && id <= 1) {
      if (drive->selectFreewheel(id, t) && id)
        drainMotor();
    } else if (r.is("relay", relay.id, "stop", 0))
      drive->stop(false);
    else if (r.is("relay", relay.id, "hard-stop", 0))
      drive->stop(true);
    else if (r.is("relay", relay.id, "upload", 0))
      return relay.reply(r.seq, drive->grant(t) ? "granted" : "denied");
    else if (r.is("relay", relay.id, "d", 4) || r.is("relay", relay.id, "r", 4)) {
      char line[64];
      ControlSample sample;
      int len =
          snprintf(line, sizeof line, "%s %s %s %s %s", r.op, r.args[0], r.args[1], r.args[2], r.args[3]);
      if (len >= int(sizeof line) || !parseControl(line, sample))
        return false;
      drive->sample(sample, pct, t);
    } else if (r.is("relay", relay.id, "poll", 0)) {
      auto &d = *drive;
      auto &w = d.wheels;
      auto &f = w.last;
      uint64_t ticket = 0;
      if (w.fresh(t) && d.driver && d.compatible() && !d.update) {
        ticket = (uint64_t(nonce()) << 32) | nonce();
        d.issue(ticket, t);
      }
      char body[152];
      int n = snprintf(body, sizeof body, "state %u %016llx %d %d %s %d %d %d %d %d %d %d %d %u %d", d.driver,
                       (unsigned long long)ticket, d.armed, d.blockedAll(t) ? 15 : d.unavailable(), d.reason,
                       d.sent.speed, d.sent.steer, f.speedL, f.speedR, f.batVoltage, f.boardTemp,
                       w.fresh(t) ? int(t - w.sampledAt) : -1, d.freewheel ? (d.released ? 2 : 1) : 0,
                       d.stillAt ? t - d.stillAt : 0, d.rest);
      return n > 0 && n < int(sizeof body) && relay.reply(r.seq, body);
    } else
      return false;
    return true;
  }
  void usb(Device &d, uint32_t t) {
    if (!d.connect(t))
      return;
    uint8_t bytes[512];
    int n = d.port.receive(bytes, sizeof bytes);
    bool ok = n >= 0;
    for (int i = 0; ok && i < n; i++) {
      wire::Record r;
      int v = d.lines.feed(bytes[i], r);
      if (v < 0 && d.active)
        ok = false;
      if (v > 0)
        ok = &d == &relay ? relayReply(r, t) : readerReply(r, t);
    }
    if (ok && d.active && &d == &reader) {
      if (waiting && t - lastPoll >= 80) {
        drive->fault(sensor);
        waiting = false;
        if (++missed >= 2) {
          missed = 0;
          ok = false;
        }
      }
      if (ok && !waiting && t - lastPoll >= 40) {
        sensor = 1 - sensor;
        lastPoll = t;
        waiting = true;
        ok = d.reply(++d.seq, sensor ? "read 1" : "read 0");
      }
    }
    if (&d == &relay && d.active && t - relayAt >= 250)
      ok = false;
    if (!ok) {
      if (&d == &relay)
        drive->driverChanged(0);
      else {
        drive->fault(0);
        drive->fault(1);
        waiting = false;
      }
      d.reset();
    }
  }
  void feedback(uint32_t t) {
    if (!motor.connected()) {
      if (t - lastOpen < 200)
        return;
      lastOpen = t;
      if (!motor.openPort(motorPath))
        return;
      drained = t;
    }
    uint8_t data[512];
    int n = motor.receive(data, sizeof data);
    if (n < 0 || n == sizeof data || t - drained >= 250) {
      if (n >= 0) {
        drainMotor();
        drive->lostFeedback();
        return;
      }
      motor.closePort();
      parser = {};
      partial = false;
      drive->lostFeedback();
      return;
    }
    hover::Feedback f;
    bool found = false;
    uint32_t at = partial ? firstByte : drained;
    for (int k = 0; k < n; k++)
      if (parser.feed(data[k], f))
        found = true;
    if (found)
      drive->feedback(f, at, t);
    if (!partial || found)
      firstByte = drained;
    partial = parser.partial();
    drained = t;
  }
  void service() {
    uint64_t current = microsNow();
    clockCheck(current);
    uint32_t t = ms();
    drive->ready = active && configured && !configurationChanged && !recovering && t - configAt < 750 &&
                   t - activeAt < 750;
    drive->expire(t);
    feedback(t);
    usb(reader, t);
    usb(relay, t);
    if (current - lastRequest >= 5000) {
      Target v;
      int64_t stamp = std::max(now().nanoseconds(), lastStamp + 1);
      if (drive->request(t, stamp, v)) {
        Twist msg;
        msg.header.stamp = rclcpp::Time(stamp);
        msg.header.frame_id = "base_link";
        msg.twist.linear.x = v.x;
        msg.twist.angular.z = v.z;
        request->publish(msg);
        lastStamp = stamp;
        lastRequest = current;
      }
    }
    if (microsNow() - lastWrite < 5000 || !motor.idle())
      return;
    Decision d;
    if (!drive->decide(ms(), d))
      return;
    uint8_t bytes[hover::COMMAND_SIZE];
    d.encode(bytes);
    lastWrite = microsNow();
    if (!motor.send(bytes, sizeof bytes)) {
      drive->lostFeedback();
      return;
    }
    auto before = drive->confirmation;
    drive->submitted(ms(), d);
    if (before != drive->confirmation)
      drainMotor();
  }
};
} // namespace pit
int main(int argc, char **argv) {
  rclcpp::init(argc, argv);
  rclcpp::spin(std::make_shared<pit::Control>());
  rclcpp::shutdown();
}
