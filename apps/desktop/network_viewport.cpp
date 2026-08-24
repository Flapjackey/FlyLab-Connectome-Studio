#include "network_viewport.hpp"

#include <QHelpEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QTimer>
#include <QToolTip>
#include <QWheelEvent>
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace flylab::desktop {
namespace {
constexpr float kPi = 3.14159265358979323846F;
constexpr float kActivityDynamicRangeOrders = 9.0F;

QColor activity_color(const float activity) {
  const auto interpolate = [](const QColor& from, const QColor& to, const float amount) {
    return QColor::fromRgbF(from.redF() + (to.redF() - from.redF()) * amount,
                            from.greenF() + (to.greenF() - from.greenF()) * amount,
                            from.blueF() + (to.blueF() - from.blueF()) * amount);
  };
  constexpr float transition = 0.72F;
  return activity < transition
             ? interpolate(QColor{80, 135, 220}, QColor{58, 220, 184}, activity / transition)
             : interpolate(QColor{58, 220, 184}, QColor{255, 190, 70},
                           (activity - transition) / (1.0F - transition));
}
}  // namespace

NetworkViewport::NetworkViewport(QWidget* parent) : QWidget(parent) {
  setObjectName("modelViewport");
  setMinimumSize(640, 420);
  setMouseTracking(true);
  setFocusPolicy(Qt::StrongFocus);

  constexpr int node_count = 28;
  nodes_.reserve(node_count);
  for (int index = 0; index < node_count; ++index) {
    const auto angle = static_cast<float>(index) * 2.3999632F;
    const auto normalized = (2.0F * static_cast<float>(index) / (node_count - 1)) - 1.0F;
    const auto radius = std::sqrt(std::max(0.0F, 1.0F - normalized * normalized));
    nodes_.push_back({1000 + index, radius * std::cos(angle), normalized, radius * std::sin(angle),
                      QString{"DEMO-%1"}.arg(index), tr("демонстрационный"),
                      index % 3 == 0 ? tr("сенсорный") : tr("внутренний"), 0.0, 0.0, 0.0, false});
  }
  for (int index = 0; index + 1 < node_count; ++index) edges_.push_back({index, index + 1, 1.0F});
  for (int index = 0; index + 5 < node_count; index += 2)
    edges_.push_back({index, index + 5, 0.5F});
  select_trace(0);

  auto* timer = new QTimer{this};
  timer->setInterval(180);
  connect(timer, &QTimer::timeout, this, [this] {
    if (!active_path_.empty()) animation_step_ = (animation_step_ + 1) % active_path_.size();
    update();
  });
  timer->start();
}

bool NetworkViewport::load_run_artifacts(const QString& network_json, const QString& activity_csv,
                                         QString& error) {
  constexpr std::size_t max_nodes = 5000;
  constexpr std::size_t max_edges = 50000;
  constexpr std::size_t max_activity_values = 2'000'000;
  try {
    const auto document = nlohmann::json::parse(network_json.toStdString());
    if (document.at("schema_version").get<int>() != 1)
      throw std::runtime_error{"unsupported network schema"};
    const auto& neurons = document.at("neurons");
    const auto& edges = document.at("edges");
    if (!neurons.is_array() || neurons.empty() || neurons.size() > max_nodes)
      throw std::runtime_error{"invalid neuron count"};
    if (!edges.is_array() || edges.size() > max_edges)
      throw std::runtime_error{"invalid edge count"};

    QString loaded_layout_kind;
    QString loaded_coordinate_space;
    QString loaded_coordinate_units;
    const auto has_layout = document.contains("layout");
    if (has_layout) {
      const auto& layout = document.at("layout");
      loaded_layout_kind = QString::fromStdString(layout.at("kind").get<std::string>());
      loaded_coordinate_space =
          QString::fromStdString(layout.at("coordinate_space").get<std::string>());
      loaded_coordinate_units = QString::fromStdString(layout.at("units").get<std::string>());
      if (loaded_layout_kind.isEmpty() || loaded_coordinate_space.isEmpty() ||
          loaded_coordinate_units.isEmpty())
        throw std::runtime_error{"layout provenance is incomplete"};
    }

    std::vector<Node> loaded_nodes;
    std::vector<std::array<double, 3>> source_positions;
    loaded_nodes.reserve(neurons.size());
    source_positions.reserve(neurons.size());
    for (std::size_t index = 0; index < neurons.size(); ++index) {
      const auto& value = neurons[index];
      if (value.at("local_index").get<std::size_t>() != index)
        throw std::runtime_error{"neuron indices are not contiguous"};
      const auto angle = static_cast<float>(index) * 2.3999632F;
      const auto normalized =
          neurons.size() == 1
              ? 0.0F
              : (2.0F * static_cast<float>(index) / static_cast<float>(neurons.size() - 1)) - 1.0F;
      const auto radius = std::sqrt(std::max(0.0F, 1.0F - normalized * normalized));
      std::array<double, 3> source_position{};
      if (has_layout) {
        const auto& position = value.at("position");
        source_position = {position.at("x").get<double>(), position.at("y").get<double>(),
                           position.at("z").get<double>()};
        if (!std::ranges::all_of(source_position,
                                 [](const double coordinate) { return std::isfinite(coordinate); }))
          throw std::runtime_error{"layout coordinate is not finite"};
      } else if (value.contains("position")) {
        throw std::runtime_error{"neuron position requires layout provenance"};
      }
      source_positions.push_back(source_position);
      loaded_nodes.push_back(
          {static_cast<int>(index), radius * std::cos(angle), normalized, radius * std::sin(angle),
           QString::fromStdString(value.at("source_neuron_id").get<std::string>()),
           QString::fromStdString(value.value("cell_type", "unknown")),
           QString::fromStdString(value.value("role", "unknown")), source_position[0],
           source_position[1], source_position[2], has_layout});
    }
    if (has_layout) {
      auto minimum = source_positions.front();
      auto maximum = source_positions.front();
      for (const auto& position : source_positions)
        for (std::size_t axis = 0; axis < 3; ++axis) {
          minimum[axis] = std::min(minimum[axis], position[axis]);
          maximum[axis] = std::max(maximum[axis], position[axis]);
        }
      const auto span =
          std::max({maximum[0] - minimum[0], maximum[1] - minimum[1], maximum[2] - minimum[2]});
      if (span <= std::numeric_limits<double>::epsilon())
        throw std::runtime_error{"layout coordinates have zero extent"};
      for (std::size_t index = 0; index < loaded_nodes.size(); ++index) {
        loaded_nodes[index].x = static_cast<float>(
            (source_positions[index][0] - (minimum[0] + maximum[0]) * 0.5) * 2.0 / span);
        loaded_nodes[index].y = static_cast<float>(
            (source_positions[index][1] - (minimum[1] + maximum[1]) * 0.5) * 2.0 / span);
        loaded_nodes[index].z = static_cast<float>(
            (source_positions[index][2] - (minimum[2] + maximum[2]) * 0.5) * 2.0 / span);
      }
    }

    std::vector<Edge> loaded_edges;
    loaded_edges.reserve(edges.size());
    for (const auto& value : edges) {
      const auto source = value.at("source").get<int>();
      const auto target = value.at("target").get<int>();
      const auto weight = value.at("weight").get<float>();
      if (source < 0 || target < 0 || source >= static_cast<int>(loaded_nodes.size()) ||
          target >= static_cast<int>(loaded_nodes.size()) || !std::isfinite(weight))
        throw std::runtime_error{"invalid edge"};
      loaded_edges.push_back({source, target, weight});
    }

    const auto lines = activity_csv.split('\n', Qt::SkipEmptyParts);
    if (lines.empty() || lines.front().trimmed() != "step,neuron,value")
      throw std::runtime_error{"invalid activity header"};
    std::vector<std::vector<float>> loaded_activity;
    std::vector<int> loaded_steps;
    auto loaded_activity_peak = 0.0F;
    std::size_t sample_count = 0;
    int previous_step = -1;
    for (int line_index = 1; line_index < lines.size(); ++line_index) {
      const auto fields = lines[line_index].trimmed().split(',');
      bool step_ok = false;
      bool neuron_ok = false;
      bool value_ok = false;
      const auto step = fields.size() == 3 ? fields[0].toInt(&step_ok) : -1;
      const auto neuron = fields.size() == 3 ? fields[1].toInt(&neuron_ok) : -1;
      const auto activity = fields.size() == 3 ? fields[2].toFloat(&value_ok) : 0.0F;
      if (!step_ok || !neuron_ok || !value_ok || step < 0 || step > 10000 || neuron < 0 ||
          neuron >= static_cast<int>(loaded_nodes.size()) || !std::isfinite(activity))
        throw std::runtime_error{"invalid activity row"};
      if (++sample_count > max_activity_values) throw std::runtime_error{"activity is too large"};
      loaded_activity_peak = std::max(loaded_activity_peak, std::abs(activity));
      if (step != previous_step) {
        if (step < previous_step) throw std::runtime_error{"activity steps are not ordered"};
        previous_step = step;
        loaded_steps.push_back(step);
        loaded_activity.emplace_back(loaded_nodes.size());
      }
      loaded_activity.back()[neuron] = activity;
    }
    if (loaded_activity.empty()) throw std::runtime_error{"activity is empty"};

    nodes_ = std::move(loaded_nodes);
    edges_ = std::move(loaded_edges);
    activity_ = std::move(loaded_activity);
    activity_steps_ = std::move(loaded_steps);
    activity_peak_ = loaded_activity_peak;
    layout_kind_ = loaded_layout_kind;
    coordinate_space_ = loaded_coordinate_space;
    coordinate_units_ = loaded_coordinate_units;
    active_path_.clear();
    hovered_node_ = -1;
    demonstration_ = false;
    error.clear();
    emit timeline_ready(static_cast<int>(activity_.size()));
    select_trace(0);
    return true;
  } catch (const std::exception& exception) {
    error = tr("Некорректные артефакты визуализации: %1").arg(exception.what());
    return false;
  }
}

int NetworkViewport::model_step_at(const int trace_index) const {
  if (trace_index < 0 || trace_index >= static_cast<int>(activity_steps_.size())) return -1;
  return activity_steps_[trace_index];
}

void NetworkViewport::select_trace(const int trace_index) {
  if (!demonstration_) {
    current_step_ = std::clamp(trace_index, 0, static_cast<int>(activity_.size()) - 1);
    emit trace_changed(current_step_, model_step_at(current_step_));
    update();
    return;
  }
  active_path_.clear();
  const auto start = std::clamp(trace_index * 3, 0, static_cast<int>(nodes_.size()) - 1);
  for (int offset = 0; offset < 9 && start + offset < static_cast<int>(nodes_.size()); ++offset)
    active_path_.push_back(start + offset);
  animation_step_ = 0;
  update();
}

void NetworkViewport::reset_view() {
  yaw_ = -0.45F;
  pitch_ = 0.28F;
  zoom_ = 1.0F;
  update();
}

std::vector<NetworkViewport::ProjectedNode> NetworkViewport::project_nodes() const {
  std::vector<ProjectedNode> projected;
  projected.reserve(nodes_.size());
  const auto cy = std::cos(yaw_);
  const auto sy = std::sin(yaw_);
  const auto cp = std::cos(pitch_);
  const auto sp = std::sin(pitch_);
  const auto scale = std::min(width(), height()) * 0.72F * zoom_;
  const QPointF center{width() * 0.5, height() * 0.5};
  for (const auto& node : nodes_) {
    const auto rotated_x = cy * node.x + sy * node.z;
    const auto rotated_z = -sy * node.x + cy * node.z;
    const auto rotated_y = cp * node.y - sp * rotated_z;
    const auto depth = sp * node.y + cp * rotated_z;
    const auto perspective = 1.0F / (2.8F - depth * 0.55F);
    projected.push_back(
        {center + QPointF{rotated_x * scale * perspective, -rotated_y * scale * perspective},
         depth});
  }
  return projected;
}

void NetworkViewport::paintEvent(QPaintEvent*) {
  QPainter painter{this};
  painter.setRenderHint(QPainter::Antialiasing);
  painter.fillRect(rect(), QColor{14, 18, 28});
  const auto projected = project_nodes();

  const auto* frame = !demonstration_ && !activity_.empty() ? &activity_[current_step_] : nullptr;
  const auto activity_floor = activity_peak_ * std::pow(10.0F, -kActivityDynamicRangeOrders);
  const auto normalized_activity = [frame, peak = activity_peak_, activity_floor](const int index) {
    if (frame == nullptr || peak <= std::numeric_limits<float>::epsilon()) return 0.0F;
    const auto magnitude = std::abs((*frame)[index]);
    if (magnitude <= activity_floor) return 0.0F;
    return std::clamp(std::log10(magnitude / activity_floor) / kActivityDynamicRangeOrders, 0.0F,
                      1.0F);
  };
  const auto edge_budget = zoom_ < 0.8F ? std::size_t{4000} : std::size_t{15000};
  const auto edge_stride =
      std::max<std::size_t>(1, (edges_.size() + edge_budget - 1) / edge_budget);
  for (std::size_t edge_index = 0; edge_index < edges_.size(); ++edge_index) {
    const auto& edge = edges_[edge_index];
    const auto activity = std::min(normalized_activity(edge.from), normalized_activity(edge.to));
    if (edge_index % edge_stride != 0 && activity <= 0.05F) continue;
    auto edge_color = activity > 0.05F ? activity_color(activity) : QColor{70, 88, 110};
    edge_color.setAlpha(activity > 0.05F ? 80 + static_cast<int>(activity * 150.0F) : 120);
    painter.setPen(QPen{edge_color, activity > 0.05F ? 1.0 + activity * 2.0 : 1.0});
    painter.drawLine(projected[edge.from].position, projected[edge.to].position);
  }

  painter.setPen(QPen{QColor{62, 225, 190, 210}, 2.5});
  for (std::size_t index = 1; index < active_path_.size(); ++index)
    painter.drawLine(projected[active_path_[index - 1]].position,
                     projected[active_path_[index]].position);

  std::vector<int> order(nodes_.size());
  for (int index = 0; index < static_cast<int>(order.size()); ++index) order[index] = index;
  std::sort(order.begin(), order.end(), [&projected](const int left, const int right) {
    return projected[left].depth < projected[right].depth;
  });
  const auto node_budget = zoom_ < 0.7F ? std::size_t{1500} : std::size_t{5000};
  const auto node_stride =
      std::max<std::size_t>(1, (nodes_.size() + node_budget - 1) / node_budget);
  for (const auto index : order) {
    const auto active =
        std::find(active_path_.begin(), active_path_.end(), index) != active_path_.end();
    const auto pulse = !active_path_.empty() && active_path_[animation_step_] == index;
    const auto hovered = hovered_node_ == index;
    const auto activity = normalized_activity(index);
    if (static_cast<std::size_t>(index) % node_stride != 0 && activity <= 0.05F && !hovered)
      continue;
    const auto radius =
        pulse ? 10.0 : (hovered ? 8.0 : 5.0 + projected[index].depth + activity * 4.0);
    painter.setPen(QPen{hovered ? QColor{255, 255, 255} : QColor{25, 35, 50}, 1.5});
    painter.setBrush(pulse ? QColor{255, 190, 70}
                           : (active ? QColor{58, 220, 184} : activity_color(activity)));
    painter.drawEllipse(projected[index].position, radius, radius);
  }

  painter.setPen(QColor{185, 198, 215});
  painter.drawText(QRect{16, 12, width() - 32, 44}, Qt::AlignLeft | Qt::AlignTop,
                   tr("ЛКМ: вращение  •  Колесо: масштаб  •  Наведение: информация"));
  if (!demonstration_) {
    const auto active_neurons =
        frame == nullptr
            ? 0
            : static_cast<int>(std::ranges::count_if(*frame, [activity_floor](const float value) {
                return std::abs(value) > activity_floor;
              }));
    painter.setPen(QColor{145, 210, 195});
    painter.drawText(QRect{16, 34, width() - 32, 24}, Qt::AlignLeft | Qt::AlignTop,
                     activity_peak_ <= std::numeric_limits<float>::epsilon()
                         ? tr("Активность отсутствует на всём запуске")
                         : tr("Активных нейронов: %1/%2  •  лог. шкала: %3 … %4")
                               .arg(active_neurons)
                               .arg(nodes_.size())
                               .arg(activity_floor, 0, 'g', 3)
                               .arg(activity_peak_, 0, 'g', 3));
  }
  painter.setPen(QColor{130, 145, 165});
  painter.drawText(
      QRect{16, height() - 34, width() - 32, 24}, Qt::AlignLeft | Qt::AlignVCenter,
      demonstration_ ? tr("Демонстрационная топология — реальные данные ещё не загружены")
                     : tr("Реальный запуск • шаг модели %1 (%2 из %3 записанных) • компоновка: %4")
                           .arg(model_step_at(current_step_))
                           .arg(current_step_ + 1)
                           .arg(activity_.size())
                           .arg(layout_kind_.isEmpty() ? tr("синтетическая сфера") : layout_kind_));
}

void NetworkViewport::mousePressEvent(QMouseEvent* event) {
  if (event->button() == Qt::LeftButton) drag_origin_ = event->position().toPoint();
}

void NetworkViewport::mouseMoveEvent(QMouseEvent* event) {
  if (event->buttons().testFlag(Qt::LeftButton)) {
    const auto delta = event->position().toPoint() - drag_origin_;
    drag_origin_ = event->position().toPoint();
    yaw_ += delta.x() * kPi / 720.0F;
    pitch_ = std::clamp(pitch_ + delta.y() * kPi / 720.0F, -1.45F, 1.45F);
    hovered_node_ = -1;
    update();
    return;
  }
  update_hover(event->position().toPoint());
}

void NetworkViewport::wheelEvent(QWheelEvent* event) {
  zoom_ = std::clamp(zoom_ * (event->angleDelta().y() > 0 ? 1.12F : 0.89F), 0.45F, 2.8F);
  update();
}

void NetworkViewport::leaveEvent(QEvent*) {
  hovered_node_ = -1;
  QToolTip::hideText();
  update();
}

void NetworkViewport::update_hover(const QPoint& position) {
  const auto projected = project_nodes();
  auto nearest = -1;
  auto nearest_distance = 144.0;
  for (int index = 0; index < static_cast<int>(projected.size()); ++index) {
    const auto delta = projected[index].position - QPointF{position};
    const auto distance = delta.x() * delta.x() + delta.y() * delta.y();
    if (distance < nearest_distance) {
      nearest = index;
      nearest_distance = distance;
    }
  }
  if (hovered_node_ == nearest) return;
  hovered_node_ = nearest;
  if (nearest >= 0) {
    const auto& node = nodes_[nearest];
    const auto activity =
        demonstration_ || activity_.empty() ? 0.0F : activity_[current_step_][nearest];
    QToolTip::showText(
        mapToGlobal(position),
        tr("Нейрон %1\nИдентификатор источника: %2\nТип: %3\nРоль: %4\nАктивность: %5%6")
            .arg(node.id)
            .arg(node.source_id, node.cell_type, node.group)
            .arg(activity, 0, 'g', 6)
            .arg(node.has_source_position ? tr("\nКоординаты: %1, %2, %3 (%4; %5)")
                                                .arg(node.source_x, 0, 'g', 8)
                                                .arg(node.source_y, 0, 'g', 8)
                                                .arg(node.source_z, 0, 'g', 8)
                                                .arg(coordinate_space_, coordinate_units_)
                                          : QString{}),
        this);
  } else {
    QToolTip::hideText();
  }
  update();
}

}  // namespace flylab::desktop
