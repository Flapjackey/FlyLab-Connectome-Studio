#pragma once

#include <QPoint>
#include <QWidget>
#include <vector>

namespace flylab::desktop {

class NetworkViewport final : public QWidget {
  Q_OBJECT

 public:
  explicit NetworkViewport(QWidget* parent = nullptr);
  [[nodiscard]] bool load_run_artifacts(const QString& network_json, const QString& activity_csv,
                                        QString& error);
  [[nodiscard]] bool is_demo() const { return demonstration_; }
  [[nodiscard]] int node_count() const { return static_cast<int>(nodes_.size()); }
  [[nodiscard]] int edge_count() const { return static_cast<int>(edges_.size()); }
  [[nodiscard]] int time_step_count() const { return static_cast<int>(activity_.size()); }
  [[nodiscard]] int model_step_at(int trace_index) const;
  [[nodiscard]] int current_trace_index() const { return current_step_; }
  [[nodiscard]] float activity_peak() const { return activity_peak_; }
  [[nodiscard]] bool has_coordinate_layout() const { return !layout_kind_.isEmpty(); }
  [[nodiscard]] QString layout_kind() const { return layout_kind_; }
  [[nodiscard]] QString coordinate_space() const { return coordinate_space_; }
  [[nodiscard]] QString coordinate_units() const { return coordinate_units_; }

 public slots:
  void select_trace(int trace_index);
  void reset_view();

 signals:
  void timeline_ready(int trace_count);
  void trace_changed(int trace_index, int model_step);

 protected:
  void paintEvent(QPaintEvent* event) override;
  void mousePressEvent(QMouseEvent* event) override;
  void mouseMoveEvent(QMouseEvent* event) override;
  void wheelEvent(QWheelEvent* event) override;
  void leaveEvent(QEvent* event) override;

 private:
  struct Node {
    int id{};
    float x{};
    float y{};
    float z{};
    QString source_id;
    QString cell_type;
    QString group;
    double source_x{};
    double source_y{};
    double source_z{};
    bool has_source_position{};
  };

  struct Edge {
    int from{};
    int to{};
    float weight{};
  };

  struct ProjectedNode {
    QPointF position;
    float depth{};
  };

  [[nodiscard]] std::vector<ProjectedNode> project_nodes() const;
  void update_hover(const QPoint& position);

  std::vector<Node> nodes_;
  std::vector<Edge> edges_;
  std::vector<std::vector<float>> activity_;
  std::vector<int> activity_steps_;
  float activity_peak_{};
  std::vector<int> active_path_;
  QPoint drag_origin_;
  float yaw_{-0.45F};
  float pitch_{0.28F};
  float zoom_{1.0F};
  int hovered_node_{-1};
  int animation_step_{};
  int current_step_{};
  bool demonstration_{true};
  QString layout_kind_;
  QString coordinate_space_;
  QString coordinate_units_;
};

}  // namespace flylab::desktop
