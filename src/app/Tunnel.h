#pragma once
// A live particle wind tunnel run inside the app: builds the case, runs a
// few GPU steps every frame (so the window never freezes), keeps the force
// history and colours the picture of the flow.
// Two kinds: the Schäfer & Turek cylinder checks, and any mesh (the user's
// wing now, whole airframes later).

#include <glm/vec3.hpp>
#include <glm/vec2.hpp>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include <glad/gl.h>

#include "app/Project.h"
#include "solvers/lbm/CylinderBenchmark.h"
#include "solvers/lbm/LbmGpu.h"
#include "solvers/lbm/WingTunnel.h"

namespace aw {

// Everything about the design that a wing test depends on, as text (to spot edits).
std::string designKey(const Project& project);

// Rough lift coefficient for comparison: thin-airfoil theory for the camber,
// lift slope 2*pi*AR/(AR+2) for a finite wing, area-weighted twist.
double roughWingLift(const Project& project, const WingGeometry& geometry);

class TunnelSession {
public:
    // Return nullptr and fill `error` if the GPU can't run it.
    static std::unique_ptr<TunnelSession> startCylinder(lbm::CylinderCase which, int cellsPerDiameter,
                                                        const std::filesystem::path& shaderDir, std::string& error);
    static std::unique_ptr<TunnelSession> startShape(const Mesh& mesh, const lbm::ShapeTunnelSetup& setup,
                                                     const std::filesystem::path& shaderDir, std::string& error);
    ~TunnelSession();
    TunnelSession(const TunnelSession&) = delete;
    TunnelSession& operator=(const TunnelSession&) = delete;

    void advance();  // one frame's worth of steps, if running
    // mode 0 speed, 1 swirl. view 0 = side (slice across the span at `slice`,
    // 0 = root, 1 = tip), 1 = top (slice through the shape's middle height).
    // The cylinder cases always show their one slice.
    // lines: also trace flow lines (see flowLines()).
    void updatePicture(int mode, int view, double slice, bool smoke, bool lines = false);

    bool running = true;

    [[nodiscard]] bool isShape() const { return shape_ != nullptr; }
    [[nodiscard]] const lbm::LbmDomain& domain() const { return shape_ ? shape_->domain : cylinder_->domain; }
    [[nodiscard]] const lbm::CylinderRun& cylinder() const { return *cylinder_; }
    [[nodiscard]] const lbm::ShapeTunnelRun& shape() const { return *shape_; }
    [[nodiscard]] double timeStep() const { return shape_ ? shape_->dt : cylinder_->dt; }

    // Picture: texture plus the part of it in use.
    [[nodiscard]] GLuint picture() const { return texture_; }
    [[nodiscard]] int pictureWidth() const { return picW_; }
    [[nodiscard]] int pictureHeight() const { return picH_; }
    [[nodiscard]] float pictureUsedV() const { return static_cast<float>(picH_) / static_cast<float>(texH_); }
    [[nodiscard]] int textureWidth() const { return texW_; }
    [[nodiscard]] int textureHeight() const { return texH_; }
    // Part of the picture worth showing, in texels: x0..x1 across, v0..v1 up.
    // Shapes: zoomed to the shape and its near wake. Cylinders: everything.
    struct Crop {
        float x0, x1, v0, v1;
    };
    [[nodiscard]] Crop pictureCrop() const;
    // Shape only: the smooth outline where the slice cuts the shape, as closed
    // loops in picture cells (x across, up), from the exact mesh.
    [[nodiscard]] const std::vector<std::vector<glm::vec2>>& outline() const { return outline_; }
    // Flow lines from the last picture: points (x, up, swirl) in picture
    // cells, and the swirl shown at full colour (as in the Swirl picture).
    [[nodiscard]] const std::vector<std::vector<glm::vec3>>& flowLines() const { return lines_; }
    [[nodiscard]] float swirlScale() const { return swirlScale_; }

    [[nodiscard]] double simulatedTime() const { return static_cast<double>(solver_->steps()) * timeStep(); }
    [[nodiscard]] std::uint64_t steps() const { return solver_->steps(); }
    [[nodiscard]] double stepsPerSecond() const { return stepsPerSecond_; }
    // Cylinder: Cd and Cl as in the paper. Shape: CD and CL on the reference area.
    [[nodiscard]] double cd() const { return cd_; }
    [[nodiscard]] double cl() const { return cl_; }
    // Shape only: smoothed over about two chord lengths of travel.
    [[nodiscard]] double liftN() const { return liftAvg_; }
    [[nodiscard]] double dragN() const { return dragAvg_; }
    [[nodiscard]] double clAvg() const { return clAvg_; }
    [[nodiscard]] double cdAvg() const { return cdAvg_; }
    // Shedding: Strouhal number and peaks from the last 3 lift periods (0 until known).
    [[nodiscard]] double strouhal() const;
    [[nodiscard]] double clMax() const;
    [[nodiscard]] double cdMax() const { return cdMax_; }
    // True once the shedding repeats steadily (same test as --validate).
    [[nodiscard]] bool settled() const { return lift_.settled(3, 1e-3, 2e-3); }
    // Shape: how many chord lengths the air has moved past it so far.
    [[nodiscard]] double chordsTravelled() const;
    // Start-up: a shape's tunnel starts from still air and brings the wind up
    // gradually. 0 = still, 1 = full wind (cylinders start at full wind).
    [[nodiscard]] double startProgress() const;
    // Simulated time [s] when the wind reaches full speed (0 = no start-up).
    [[nodiscard]] double startEndTime() const;
    // Flow lines appear at this start-up progress and are fully shown at kLinesFull.
    static constexpr double kLinesFrom = 0.3, kLinesFull = 0.6;
    [[nodiscard]] bool blewUp() const { return blewUp_; }
    [[nodiscard]] const std::vector<double>& historyTime() const { return t_; }
    [[nodiscard]] const std::vector<double>& historyCd() const { return cdHist_; }
    [[nodiscard]] const std::vector<double>& historyCl() const { return clHist_; }

private:
    TunnelSession() = default;
    bool startGpu(const std::filesystem::path& shaderDir, std::string& error);

    std::unique_ptr<lbm::CylinderRun> cylinder_;
    std::unique_ptr<lbm::ShapeTunnelRun> shape_;
    std::unique_ptr<lbm::LbmGpu> solver_;
    GLuint texture_ = 0;
    int texW_ = 1, texH_ = 1, picW_ = 1, picH_ = 1;
    int stepsPerFrame_ = 1;
    int lastAxis_ = -1, lastIndex_ = -1;
    int axis_ = 2;
    int outlineAxis_ = -1, outlineIndex_ = -1;
    std::vector<std::vector<glm::vec2>> outline_;
    std::vector<std::vector<glm::vec3>> lines_;
    std::vector<glm::vec2> sliceVel_;
    void traceLines(int rows);
    float swirlScale_ = 1.0f;
    void buildOutline(int axis, int index);
    std::uint64_t smokeSteps_ = 0;
    double cd_ = 0.0, cl_ = 0.0, cdMax_ = 0.0;
    double liftAvg_ = 0.0, dragAvg_ = 0.0, clAvg_ = 0.0, cdAvg_ = 0.0;
    bool blewUp_ = false;
    lbm::PeriodAnalyzer lift_;
    std::vector<double> t_, cdHist_, clHist_;
    double rateClock_ = 0.0;
    std::uint64_t rateSteps_ = 0;
    double stepsPerSecond_ = 0.0;
};

}  // namespace aw
