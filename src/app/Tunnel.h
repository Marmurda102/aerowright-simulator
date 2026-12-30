#pragma once
// Live air inside the app. It builds the tunnel and runs a few steps in every frame, so the window
// never freezes. It also keeps the forces and draws the picture.
// It can run the cylinder tests, or any shape.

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

// Everything about the design that matters for this test, as text, to notice changes.
std::string designKey(const Project& project);

// A quick guess of the lift from a simple formula, to compare with.
double roughWingLift(const Project& project, const WingGeometry& geometry);

class TunnelSession {
public:
    // Gives back nothing and fills `error` if the graphics card can't run it.
    static std::unique_ptr<TunnelSession> startCylinder(lbm::CylinderCase which, int cellsPerDiameter,
                                                        const std::filesystem::path& shaderDir, std::string& error);
    static std::unique_ptr<TunnelSession> startShape(const Mesh& mesh, const lbm::ShapeTunnelSetup& setup,
                                                     const std::filesystem::path& shaderDir, std::string& error);
    ~TunnelSession();
    TunnelSession(const TunnelSession&) = delete;
    TunnelSession& operator=(const TunnelSession&) = delete;

    void advance();  // the steps for one frame
    // mode: 0 = speed, 1 = spin. view: 0 = from the side (at `slice`, 0 = inner end, 1 = tip), 1 =
    // from the top.
    // lines: also work out the air lines.
    void updatePicture(int mode, int view, double slice, bool smoke, bool lines = false);

    bool running = true;

    [[nodiscard]] bool isShape() const { return shape_ != nullptr; }
    [[nodiscard]] const lbm::LbmDomain& domain() const { return shape_ ? shape_->domain : cylinder_->domain; }
    [[nodiscard]] const lbm::CylinderRun& cylinder() const { return *cylinder_; }
    [[nodiscard]] const lbm::ShapeTunnelRun& shape() const { return *shape_; }
    [[nodiscard]] double timeStep() const { return shape_ ? shape_->dt : cylinder_->dt; }

    // The picture, and how much of it is used.
    [[nodiscard]] GLuint picture() const { return texture_; }
    [[nodiscard]] int pictureWidth() const { return picW_; }
    [[nodiscard]] int pictureHeight() const { return picH_; }
    [[nodiscard]] float pictureUsedV() const { return static_cast<float>(picH_) / static_cast<float>(texH_); }
    [[nodiscard]] int textureWidth() const { return texW_; }
    [[nodiscard]] int textureHeight() const { return texH_; }
    // The part of the picture worth showing: close to a wing, everything for a cylinder.
    struct Crop {
        float x0, x1, v0, v1;
    };
    [[nodiscard]] Crop pictureCrop() const;
    // The smooth outline of the shape in this slice, as closed loops.
    [[nodiscard]] const std::vector<std::vector<glm::vec2>>& outline() const { return outline_; }
    // The air lines of the last picture: across, up, and spin. Also the spin that gets full
    // colour.
    [[nodiscard]] const std::vector<std::vector<glm::vec3>>& flowLines() const { return lines_; }
    [[nodiscard]] float swirlScale() const { return swirlScale_; }

    [[nodiscard]] double simulatedTime() const { return static_cast<double>(solver_->steps()) * timeStep(); }
    [[nodiscard]] std::uint64_t steps() const { return solver_->steps(); }
    [[nodiscard]] double stepsPerSecond() const { return stepsPerSecond_; }
    // Drag and lift. For a cylinder they are worked out as in the paper, for a wing with its area.
    [[nodiscard]] double cd() const { return cd_; }
    [[nodiscard]] double cl() const { return cl_; }
    // The same, averaged while the air moves about two chords.
    [[nodiscard]] double liftN() const { return liftAvg_; }
    [[nodiscard]] double dragN() const { return dragAvg_; }
    [[nodiscard]] double clAvg() const { return clAvg_; }
    [[nodiscard]] double cdAvg() const { return cdAvg_; }
    // Cylinder: how fast the wake swings (Strouhal number), and the peaks. 0 until it is known.
    [[nodiscard]] double strouhal() const;
    [[nodiscard]] double clMax() const;
    [[nodiscard]] double cdMax() const { return cdMax_; }
    // True once the wake swings evenly.
    [[nodiscard]] bool settled() const { return lift_.settled(3, 1e-3, 2e-3); }
    // How many chords the air has moved past the shape so far.
    [[nodiscard]] double chordsTravelled() const;
    // How far the wind is turned up: 0 = still, 1 = full. A cylinder starts at full.
    [[nodiscard]] double startProgress() const;
    // When the wind is at full speed [s] (0 = from the start).
    [[nodiscard]] double startEndTime() const;
    // The air lines fade in between these two.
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
