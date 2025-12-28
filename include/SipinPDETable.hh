#ifndef SIPIN_PDE_TABLE_HH
#define SIPIN_PDE_TABLE_HH

#include <string>
#include <vector>
#include <map>

// ============================================================================
// RTAResult: R, T, A 三元组
// ============================================================================
struct RTAResult {
  double R = 0.0;  // 反射率
  double T = 0.0;  // 透射率 (进入 Si)
  double A = 0.0;  // 吸收率 (epoxy bulk 吸收，仅 S3590-08)
};

// ============================================================================
// SipinRTATable: (λ, θ) → (R, T, A) 表
// ============================================================================
// CSV 格式: wavelength_nm, theta_deg, reflectance, transmittance, absorptance
// 三路判决:
//   p_det = IQE × T
//   p_die = A + (1 - IQE) × T
//   p_ref = R
// 归一化: R + T + A = 1
class SipinRTATable {
public:
  bool LoadFromCsv(const std::string& path, std::string* errMsg = nullptr);
  bool IsLoaded() const { return loaded_; }
  const std::string& Path() const { return path_; }

  // 获取 (R, T, A)
  RTAResult GetRTA(double wavelength_nm, double theta_deg) const;

private:
  static bool ParseRow5(const std::string& line, double& wl_nm, double& theta_deg, 
                        double& R, double& T, double& A);
  static double Clamp(double x, double lo, double hi);
  static int FindLowerIndex(const std::vector<double>& grid, double x);
  RTAResult GetAt(size_t iTheta, size_t iWl) const;

  bool loaded_ = false;
  std::string path_;
  std::vector<double> wl_nm_;
  std::vector<double> theta_deg_;
  // row-major: idx = iTheta * wl_nm_.size() + iWl
  std::vector<double> r_;  // 反射率
  std::vector<double> t_;  // 透射率
  std::vector<double> a_;  // 吸收率
};

// ============================================================================
// SipinTableType: 表类型
// ============================================================================
enum class SipinTableType {
  AIR,      // Air → Si (无 grease 时，不贴合的情况)
  GREASE,   // Grease → Si (有 grease 时)
  GAGG      // GAGG → Si (无 grease 时，贴合的情况，仅 S3590-09)
};

// ============================================================================
// SipinRTATableManager: 管理多个 RTA 表
// ============================================================================
class SipinRTATableManager {
public:
  static SipinRTATableManager& Instance();

  // 从 config.hh 中读取路径并加载表
  void EnsureTablesLoaded();

  // 获取 (R, T, A)
  RTAResult GetRTA(SipinTableType type, double wavelength_nm, double theta_deg) const;

  // 检查某个表是否已加载
  bool IsLoaded(SipinTableType type) const;

private:
  SipinRTATableManager() = default;
  
  SipinRTATable tableAir_;
  SipinRTATable tableGrease_;
  SipinRTATable tableGagg_;

  std::string lastPathAir_;
  std::string lastPathGrease_;
  std::string lastPathGagg_;
  int lastModel_ = -1;  // 记录上次加载的模型
};

#endif
