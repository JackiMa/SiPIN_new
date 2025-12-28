#include "SipinPDETable.hh"
#include "config.hh"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <iostream>

namespace {
static inline std::string Trim(const std::string& s) {
  size_t b = 0;
  while (b < s.size() && std::isspace(static_cast<unsigned char>(s[b]))) b++;
  size_t e = s.size();
  while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) e--;
  return s.substr(b, e - b);
}

static inline bool StartsWith(const std::string& s, const char* pfx) {
  for (size_t i = 0; pfx[i]; ++i) {
    if (i >= s.size() || s[i] != pfx[i]) return false;
  }
  return true;
}
} // namespace

// ============================================================================
// SipinRTATable 实现
// ============================================================================

bool SipinRTATable::ParseRow5(const std::string& line, double& wl_nm, double& theta_deg, 
                              double& R, double& T, double& A) {
  std::string tmp = line;
  for (char& c : tmp) {
    if (c == ',' || c == ';' || c == '\t') c = ' ';
  }
  std::istringstream iss(tmp);
  if (!(iss >> wl_nm >> theta_deg >> R >> T >> A)) return false;
  return true;
}

double SipinRTATable::Clamp(double x, double lo, double hi) {
  if (x < lo) return lo;
  if (x > hi) return hi;
  return x;
}

int SipinRTATable::FindLowerIndex(const std::vector<double>& grid, double x) {
  if (grid.size() < 2) return 0;
  if (x <= grid.front()) return 0;
  if (x >= grid.back()) return static_cast<int>(grid.size() - 2);
  auto it = std::upper_bound(grid.begin(), grid.end(), x);
  int idx = static_cast<int>(std::distance(grid.begin(), it)) - 1;
  if (idx < 0) idx = 0;
  if (idx > static_cast<int>(grid.size() - 2)) idx = static_cast<int>(grid.size() - 2);
  return idx;
}

RTAResult SipinRTATable::GetAt(size_t iTheta, size_t iWl) const {
  const size_t nW = wl_nm_.size();
  const size_t idx = iTheta * nW + iWl;
  return {r_[idx], t_[idx], a_[idx]};
}

bool SipinRTATable::LoadFromCsv(const std::string& path, std::string* errMsg) {
  loaded_ = false;
  path_.clear();
  wl_nm_.clear();
  theta_deg_.clear();
  r_.clear();
  t_.clear();
  a_.clear();

  std::ifstream fin(path);
  if (!fin) {
    if (errMsg) *errMsg = "Cannot open file: " + path;
    return false;
  }

  std::set<double> wlSet;
  std::set<double> thSet;
  struct Key {
    double wl;
    double th;
    bool operator<(const Key& o) const {
      if (th < o.th) return true;
      if (th > o.th) return false;
      return wl < o.wl;
    }
  };
  struct RTA { double r, t, a; };
  std::map<Key, RTA> samples;

  std::string line;
  bool sawAny = false;
  while (std::getline(fin, line)) {
    line = Trim(line);
    if (line.empty()) continue;
    if (StartsWith(line, "#")) continue;
    if (line.find("wavelength") != std::string::npos) continue;  // skip header

    double wl = 0, th = 0, r = 0, t = 0, a = 0;
    if (!ParseRow5(line, wl, th, r, t, a)) {
      continue;
    }
    sawAny = true;
    wlSet.insert(wl);
    thSet.insert(th);
    samples[{wl, th}] = {r, t, a};
  }

  if (!sawAny || wlSet.size() < 2 || thSet.size() < 2) {
    if (errMsg) *errMsg = "CSV does not contain enough samples (need >=2 wavelengths and >=2 angles).";
    return false;
  }

  wl_nm_.assign(wlSet.begin(), wlSet.end());
  theta_deg_.assign(thSet.begin(), thSet.end());
  const size_t nW = wl_nm_.size();
  const size_t nT = theta_deg_.size();
  r_.assign(nT * nW, 0.0);
  t_.assign(nT * nW, 0.0);
  a_.assign(nT * nW, 0.0);

  size_t missing = 0;
  for (size_t iT = 0; iT < nT; ++iT) {
    for (size_t iW = 0; iW < nW; ++iW) {
      const Key k{wl_nm_[iW], theta_deg_[iT]};
      auto it = samples.find(k);
      const size_t idx = iT * nW + iW;
      if (it == samples.end()) {
        missing++;
        r_[idx] = 0.0;
        t_[idx] = 0.0;
        a_[idx] = 0.0;
      } else {
        r_[idx] = it->second.r;
        t_[idx] = it->second.t;
        a_[idx] = it->second.a;
      }
    }
  }
  if (missing > 0 && errMsg) {
    std::ostringstream oss;
    oss << "CSV grid has missing samples: " << missing << " (filled with 0).";
    *errMsg = oss.str();
  }

  loaded_ = true;
  path_ = path;
  return true;
}

RTAResult SipinRTATable::GetRTA(double wavelength_nm, double theta_deg) const {
  if (!loaded_ || wl_nm_.empty() || theta_deg_.empty()) 
    return {0.0, 0.0, 0.0};

  const double wl = Clamp(wavelength_nm, wl_nm_.front(), wl_nm_.back());
  const double th = Clamp(theta_deg, theta_deg_.front(), theta_deg_.back());

  const int iW = FindLowerIndex(wl_nm_, wl);
  const int iT = FindLowerIndex(theta_deg_, th);

  const double wl0 = wl_nm_[iW];
  const double wl1 = wl_nm_[iW + 1];
  const double th0 = theta_deg_[iT];
  const double th1 = theta_deg_[iT + 1];

  const double tx = (wl1 > wl0) ? (wl - wl0) / (wl1 - wl0) : 0.0;
  const double ty = (th1 > th0) ? (th - th0) / (th1 - th0) : 0.0;

  // 双线性插值 R, T, A
  auto interp = [&](const std::vector<double>& data) -> double {
    const size_t nW = wl_nm_.size();
    const double p00 = data[iT * nW + iW];
    const double p10 = data[iT * nW + iW + 1];
    const double p01 = data[(iT + 1) * nW + iW];
    const double p11 = data[(iT + 1) * nW + iW + 1];
    const double p0 = p00 + tx * (p10 - p00);
    const double p1 = p01 + tx * (p11 - p01);
    return p0 + ty * (p1 - p0);
  };

  RTAResult result;
  result.R = Clamp(interp(r_), 0.0, 1.0);
  result.T = Clamp(interp(t_), 0.0, 1.0);
  result.A = Clamp(interp(a_), 0.0, 1.0);
  
  return result;
}

// ============================================================================
// SipinRTATableManager 实现
// ============================================================================

SipinRTATableManager& SipinRTATableManager::Instance()
{
  static SipinRTATableManager instance;
  return instance;
}

void SipinRTATableManager::EnsureTablesLoaded()
{
  std::string err;

  // 检查模型是否变化，如果变化则强制重新加载
  if (g_sipin_model != lastModel_) {
    lastModel_ = g_sipin_model;
    lastPathAir_.clear();
    lastPathGrease_.clear();
    lastPathGagg_.clear();
  }

  // 根据 g_sipin_model 选择表文件路径
  std::string airPath, greasePath, gaggPath;
  std::string modelName;
  
  if (g_sipin_model == 0) {
    // S3590-09
    airPath = g_sipin_rta_csv_s3590_09_air;
    greasePath = g_sipin_rta_csv_s3590_09_grease;
    gaggPath = g_sipin_rta_csv_s3590_09_gagg;
    modelName = "S3590-09";
  } else {
    // S3590-08
    airPath = g_sipin_rta_csv_s3590_08_air;
    greasePath = g_sipin_rta_csv_s3590_08_grease;
    gaggPath = "";  // S3590-08 没有 GAGG 表
    modelName = "S3590-08";
  }

  // Air 表
  if (airPath != lastPathAir_ && !airPath.empty())
  {
    lastPathAir_ = airPath;
    if (!tableAir_.LoadFromCsv(lastPathAir_, &err))
    {
      std::cerr << "[SipinRTATableManager] Failed to load AIR RTA table: " << err << std::endl;
    }
    else
    {
      std::cout << "[SipinRTATableManager] " << modelName << " AIR RTA table loaded: " << lastPathAir_ << std::endl;
    }
  }

  // Grease 表
  if (greasePath != lastPathGrease_ && !greasePath.empty())
  {
    lastPathGrease_ = greasePath;
    if (!tableGrease_.LoadFromCsv(lastPathGrease_, &err))
    {
      std::cerr << "[SipinRTATableManager] Failed to load GREASE RTA table: " << err << std::endl;
    }
    else
    {
      std::cout << "[SipinRTATableManager] " << modelName << " GREASE RTA table loaded: " << lastPathGrease_ << std::endl;
    }
  }

  // GAGG 表 (仅 S3590-09)
  if (!gaggPath.empty() && gaggPath != lastPathGagg_)
  {
    lastPathGagg_ = gaggPath;
    if (!tableGagg_.LoadFromCsv(lastPathGagg_, &err))
    {
      std::cerr << "[SipinRTATableManager] Failed to load GAGG RTA table: " << err << std::endl;
    }
    else
    {
      std::cout << "[SipinRTATableManager] " << modelName << " GAGG RTA table loaded: " << lastPathGagg_ << std::endl;
    }
  }
}

RTAResult SipinRTATableManager::GetRTA(SipinTableType type, double wavelength_nm, double theta_deg) const
{
  switch (type)
  {
    case SipinTableType::AIR:
      return tableAir_.GetRTA(wavelength_nm, theta_deg);
    case SipinTableType::GREASE:
      return tableGrease_.GetRTA(wavelength_nm, theta_deg);
    case SipinTableType::GAGG:
      if (tableGagg_.IsLoaded()) {
        return tableGagg_.GetRTA(wavelength_nm, theta_deg);
      } else {
        // S3590-08 没有 GAGG 表，返回全反射（保守处理）
        return {1.0, 0.0, 0.0};
      }
    default:
      return {0.0, 0.0, 0.0};
  }
}

bool SipinRTATableManager::IsLoaded(SipinTableType type) const
{
  switch (type)
  {
    case SipinTableType::AIR:
      return tableAir_.IsLoaded();
    case SipinTableType::GREASE:
      return tableGrease_.IsLoaded();
    case SipinTableType::GAGG:
      return tableGagg_.IsLoaded();
    default:
      return false;
  }
}
