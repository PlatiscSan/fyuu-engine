module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>
#include <utility>

#include <vector>

#include <algorithm>
#include <functional>

#include <cmath>
#include <limits>

#include <cstdint>

#include <array>
#include <unordered_map>
#include <unordered_set>

#include <span>
#endif
module fyuu_engine:terrain;
import :world_types;
#if defined(__cpp_lib_modules)
import std;
#endif

namespace fyuu_engine::world {
	/** @brief Interpolates constrained cubic Bezier patches and expands their error-bounded mesh in parallel. */
	class TerrainMesh {
	private:
		static constexpr auto m_none = std::numeric_limits<std::size_t>::max();
		/** @brief Canonical endpoint pair identifies a shared topological edge. */
		struct Edge {
			std::size_t a, b;
			bool operator==(Edge const&) const = default;
		};
		/** @brief Hashes edge identity without storing neighbor pointers. */
		struct EdgeHash {
			std::size_t operator()(Edge const& edge) const noexcept {
				return edge.a * std::size_t{0x9e3779b9} ^ (edge.b + (edge.a >> 3));
			}
		};
		/** @brief Retains insertion history for point location and current triangle topology. */
		struct Face {
			std::array<std::size_t, 3> vertices;
			std::array<std::size_t, 3> children{};
			std::size_t child_count = 0;
			bool active = true;
		};
		/** @brief Stores one scalar cubic triangular Bezier patch and its conservative tessellation rate. */
		struct Patch {
			std::array<std::size_t, 3> vertices;
			std::array<double, 10> coefficients{};
			std::size_t steps = 1;
		};
		/** @brief Accumulates a local weighted least-squares gradient at a control vertex. */
		struct Gradient {
			double xx = 0, xy = 0, yy = 0, xz = 0, yz = 0;
			double x = 0, y = 0;
		};
		std::vector<Vector3> m_points;
		std::vector<Face> m_faces;
		std::unordered_map<Edge, std::array<std::size_t, 2>, EdgeHash> m_edges;
		std::unordered_set<Edge, EdgeHash> m_fixed;
		std::unordered_map<Edge, std::size_t, EdgeHash> m_edge_steps;
		std::vector<Edge> m_work;
		std::vector<Patch> m_patches;
		std::vector<float> m_positions;
		std::vector<float> m_uv;
		float m_size;
		/** @brief Orders endpoints so every shared edge has one aggregate identity. */
		static Edge MakeEdge(std::size_t x, std::size_t y) noexcept {
			return {std::min(x, y), std::max(x, y)};
		}
		/** @brief Computes the signed area predicate in double precision for float input. */
		static double Orient(Vector3 const& a, Vector3 const& b, Vector3 const& c) noexcept {
			return (double(b[0]) - a[0]) * (double(c[1]) - a[1]) -
			    (double(b[1]) - a[1]) * (double(c[0]) - a[0]);
		}
		/** @brief Detects proper intersections while permitting shared endpoints. */
		bool Cross(Edge a, Edge b) const noexcept {
			auto x = Orient(m_points[a.a], m_points[a.b], m_points[b.a]);
			auto y = Orient(m_points[a.a], m_points[a.b], m_points[b.b]);
			auto z = Orient(m_points[b.a], m_points[b.b], m_points[a.a]);
			auto w = Orient(m_points[b.a], m_points[b.b], m_points[a.b]);
			return ((x < 0 && y > 0) || (x > 0 && y < 0)) && ((z < 0 && w > 0) || (z > 0 && w < 0));
		}
		/** @brief Appends an oriented face and updates only its three adjacency records. */
		std::size_t Add(std::size_t a, std::size_t b, std::size_t c, std::size_t reuse = m_none) {
			auto area = Orient(m_points[a], m_points[b], m_points[c]);
			if (area == 0) {
				return m_none;
			}
			if (area < 0) {
				std::swap(b, c);
			}
			auto id = reuse == m_none ? m_faces.size() : reuse;
			if (reuse == m_none) {
				m_faces.push_back({{a, b, c}});
			} else {
				m_faces[id] = Face{{a, b, c}};
			}
			for (auto edge : {MakeEdge(a, b), MakeEdge(b, c), MakeEdge(c, a)}) {
				auto [entry, added] = m_edges.try_emplace(edge, std::array{id, m_none});
				if (!added) {
					if (entry->second[1] != m_none) {
						throw std::logic_error{"Terrain adjacency is not manifold"};
					}
					entry->second[1] = id;
				}
			}
			return id;
		}
		/** @brief Retires a face without erasing or relocating any other face. */
		void Remove(std::size_t id) {
			auto vertices = m_faces[id].vertices;
			m_faces[id].active = false;
			for (std::size_t k = 0; k < 3; ++k) {
				auto entry = m_edges.find(MakeEdge(vertices[k], vertices[(k + 1) % 3]));
				auto other = entry->second[0] == id ? entry->second[1] : entry->second[0];
				if (other == m_none) {
					m_edges.erase(entry);
				} else {
					entry->second = {other, m_none};
				}
			}
		}
		/** @brief Searches the insertion hierarchy instead of scanning the entire triangulation. */
		std::size_t Locate(Vector3 const& point) const {
			auto Contains = [&](std::size_t id) {
				auto v = m_faces[id].vertices;
				return Orient(m_points[v[0]], m_points[v[1]], point) >= 0 &&
				    Orient(m_points[v[1]], m_points[v[2]], point) >= 0 &&
				    Orient(m_points[v[2]], m_points[v[0]], point) >= 0;
			};
			auto id = Contains(0) ? std::size_t{0} : std::size_t{1};
			while (!m_faces[id].active) {
				bool found = false;
				for (std::size_t k = 0; k < m_faces[id].child_count; ++k) {
					auto child = m_faces[id].children[k];
					if (Contains(child)) {
						id = child;
						found = true;
						break;
					}
				}
				if (!found) {
					throw std::invalid_argument{"Terrain control could not be located"};
				}
			}
			return id;
		}
		/** @brief Inserts a control by splitting one face, or both incident faces when it lies on an edge. */
		void Insert(std::size_t point) {
			auto first = Locate(m_points[point]);
			auto v = m_faces[first].vertices;
			std::array<std::size_t, 2> affected{first, m_none};
			for (std::size_t k = 0; k < 3; ++k) {
				if (Orient(m_points[v[k]], m_points[v[(k + 1) % 3]], m_points[point]) == 0) {
					auto const& neighbors = m_edges.at(MakeEdge(v[k], v[(k + 1) % 3]));
					affected[1] = neighbors[0] == first ? neighbors[1] : neighbors[0];
					break;
				}
			}
			m_work.clear();
			for (auto face : affected) {
				if (face == m_none) {
					continue;
				}
				auto vertices = m_faces[face].vertices;
				for (std::size_t k = 0; k < 3; ++k) {
					m_work.push_back(MakeEdge(vertices[k], vertices[(k + 1) % 3]));
				}
				Remove(face);
			}
			for (auto face : affected) {
				if (face == m_none) {
					continue;
				}
				v = m_faces[face].vertices;
				for (std::size_t k = 0; k < 3; ++k) {
					auto child = Add(v[k], v[(k + 1) % 3], point);
					if (child != m_none) {
						m_faces[face].children[m_faces[face].child_count++] = child;
					}
				}
			}
			ImproveTopology();
		}
		/** @brief Legalizes unconstrained edges using local adjacency to remove needle triangles before cubic fitting. */
		void ImproveTopology() {
			auto& queue = m_work;
			for (std::size_t head = 0; head < queue.size(); ++head) {
				auto edge = queue[head];
				auto entry = m_edges.find(edge);
				if (entry == m_edges.end() || entry->second[1] == m_none) {
					continue;
				}
				auto adjacent = entry->second;
				auto Opposite = [&](std::size_t face) {
					for (auto p : m_faces[face].vertices) {
						if (p != edge.a && p != edge.b) {
							return p;
						}
					}
					throw std::logic_error{"Invalid terrain adjacency"};
				};
				auto p = Opposite(adjacent[0]), q = Opposite(adjacent[1]);
				if (!Cross(edge, MakeEdge(p, q))) {
					continue;
				}
				auto const& a = m_points[edge.a];
				auto const& b = m_points[edge.b];
				auto const& c = m_points[p];
				auto const& d = m_points[q];
				auto ax = double(a[0]) - d[0], ay = double(a[1]) - d[1];
				auto bx = double(b[0]) - d[0], by = double(b[1]) - d[1];
				auto cx = double(c[0]) - d[0], cy = double(c[1]) - d[1];
				auto t1 = (ax * ax + ay * ay) * (bx * cy - by * cx);
				auto t2 = (bx * bx + by * by) * (ax * cy - ay * cx);
				auto t3 = (cx * cx + cy * cy) * (ax * by - ay * bx);
				auto determinant = t1 - t2 + t3;
				if (Orient(a, b, c) < 0) {
					determinant = -determinant;
				}
				if (determinant <= (std::abs(t1) + std::abs(t2) + std::abs(t3)) * 1e-13) {
					continue;
				}
				Remove(adjacent[0]);
				Remove(adjacent[1]);
				auto first = Add(p, q, edge.a), second = Add(q, p, edge.b);
				/** @brief Both old regions are covered by the new pair; retain their DAG links for subsequent point searches. */
				for (auto parent : adjacent) {
					m_faces[parent].children = {first, second, 0};
					m_faces[parent].child_count = 2;
				}
				for (
				    auto next : {MakeEdge(edge.a, p), MakeEdge(p, edge.b), MakeEdge(edge.b, q), MakeEdge(q, edge.a)}
				) {
					queue.push_back(next);
				}
			}
		}
		/** @brief Recovers a constraint using an adjacency queue; each flip examines only two incident faces. */
		void Constrain(Edge target) {
			for (auto const& edge : m_fixed) {
				if (Cross(target, edge)) {
					throw std::invalid_argument{"Terrain constraints must not cross"};
				}
			}
			std::vector<Edge> queue;
			if (!m_edges.contains(target)) {
				for (auto const& [edge, neighbors] : m_edges) {
					if (Cross(target, edge)) {
						queue.push_back(edge);
					}
				}
			}
			auto limit = (queue.size() + 1) * (queue.size() + 1) * 8;
			for (
			    std::size_t head = 0;
			    !m_edges.contains(target) && head < queue.size() && head < limit;
			    ++head
			) {
				auto edge = queue[head];
				auto entry = m_edges.find(edge);
				if (entry == m_edges.end()) {
					continue;
				}
				auto neighbors = entry->second;
				if (neighbors[1] == m_none || m_fixed.contains(edge)) {
					throw std::invalid_argument{
					    "Terrain constraint intersects a preserved boundary"
					};
				}
				auto Opposite = [&](std::size_t id) {
					for (auto p : m_faces[id].vertices) {
						if (p != edge.a && p != edge.b) {
							return p;
						}
					}
					throw std::logic_error{"Invalid terrain face"};
				};
				auto p = Opposite(neighbors[0]), q = Opposite(neighbors[1]);
				auto replacement = MakeEdge(p, q);
				if (!Cross(edge, replacement)) {
					queue.push_back(edge);
					continue;
				}
				Remove(neighbors[0]);
				Remove(neighbors[1]);
				Add(p, q, edge.a, neighbors[0]);
				Add(q, p, edge.b, neighbors[1]);
				if (Cross(target, replacement)) {
					queue.push_back(replacement);
				}
			}
			if (!m_edges.contains(target)) {
				throw std::invalid_argument{"Terrain constraint could not be recovered"};
			}
			m_fixed.insert(target);
		}
		/** @brief Validates authoring data in O(n log n), then builds point-location and edge adjacency indices. */
		void Interpolate(Terrain const& terrain, bool generate = true) {
			if (!std::isfinite(m_size) || m_size <= 0 || m_size / 2 == 0 ||
			    !std::isfinite(terrain.max_surface_error) || terrain.max_surface_error <= 0) {
				throw std::invalid_argument{
				    "Terrain size and surface tolerance must be finite and positive"
				};
			}
			auto const& controls = terrain.control_points;
			std::vector<std::size_t> order(controls.size());
			for (std::size_t i = 0; i < controls.size(); ++i) {
				order[i] = i;
				auto const& p = controls[i];
				if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2]) ||
				    std::abs(p[0]) > m_size / 2 || std::abs(p[1]) > m_size / 2) {
					throw std::invalid_argument{
					    "Terrain control is nonfinite or outside its square"
					};
				}
			}
			std::sort(order.begin(), order.end(), [&](auto a, auto b) {
				return controls[a][0] < controls[b][0] ||
				    (controls[a][0] == controls[b][0] && controls[a][1] < controls[b][1]);
			});
			for (std::size_t i = 1; i < order.size(); ++i) {
				auto const& a = controls[order[i - 1]];
				auto const& b = controls[order[i]];
				if (a[0] == b[0] && a[1] == b[1]) {
					throw std::invalid_argument{"Terrain controls require unique XY coordinates"};
				}
			}
			/** @brief Generated regular controls bypass insertion history and build their topology directly. */
			auto width = static_cast<std::size_t>(std::sqrt(double(controls.size())));
			bool regular =
			    width >= 2 && width * width == controls.size() && terrain.constraints.empty();
			for (std::size_t y = 0; y < width && regular; ++y) {
				for (std::size_t x = 0; x < width; ++x) {
					auto const& p = controls[y * width + x];
					if (p[0] != float((double(x) / (width - 1) - .5) * m_size) ||
					    p[1] != float((double(y) / (width - 1) - .5) * m_size)) {
						regular = false;
						break;
					}
				}
			}
			if (regular) {
				m_points = controls;
				m_faces.reserve((width - 1) * (width - 1) * 2);
				m_edges.reserve(controls.size() * 3);
				for (std::size_t y = 0; y + 1 < width; ++y) {
					for (std::size_t x = 0; x + 1 < width; ++x) {
						auto a = y * width + x, b = a + 1, c = a + width, d = c + 1;
						Add(a, b, d);
						Add(a, d, c);
					}
				}
				if (generate) {
					BuildPatches(terrain.max_surface_error);
				}
				return;
			}
			m_points.reserve(controls.size() + 4);
			m_faces.reserve(controls.size() * 16 + 2);
			m_edges.reserve(controls.size() * 3 + 5);
			Add(0, 1, 2);
			Add(0, 2, 3);
			std::vector<std::size_t> mapped(controls.size());
			/** @brief A deterministic permutation prevents row-ordered controls from building a linear search history. */
			std::uint64_t permutation = 0x6a09e667f3bcc909ULL;
			for (std::size_t i = order.size(); i > 1; --i) {
				permutation += 0x9e3779b97f4a7c15ULL;
				auto value = permutation;
				value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ULL;
				value = (value ^ (value >> 27)) * 0x94d049bb133111ebULL;
				std::swap(order[i - 1], order[(value ^ (value >> 31)) % i]);
			}
			for (auto original : order) {
				auto const& point = controls[original];
				auto index = m_none;
				for (std::size_t corner = 0; corner < 4; ++corner) {
					if (point[0] == m_points[corner][0] && point[1] == m_points[corner][1]) {
						index = corner;
						break;
					}
				}
				if (index == m_none) {
					index = m_points.size();
					m_points.push_back(point);
					Insert(index);
				} else {
					m_points[index][2] = point[2];
				}
				mapped[original] = index;
			}
			for (auto const& constraint : terrain.constraints) {
				if (constraint.point_indices.size() < 2) {
					throw std::invalid_argument{"Terrain constraint requires two points"};
				}
				for (auto i : constraint.point_indices) {
					if (i >= mapped.size()) {
						throw std::out_of_range{"Terrain constraint point index"};
					}
				}
				for (std::size_t i = 1; i < constraint.point_indices.size(); ++i) {
					auto a = mapped[constraint.point_indices[i - 1]],
					     b = mapped[constraint.point_indices[i]];
					if (a == b) {
						throw std::invalid_argument{"Terrain constraint has a zero-length segment"};
					}
					std::vector<std::size_t> chain{a, b};
					auto axis = m_points[a][0] == m_points[b][0] ? 1 : 0;
					for (std::size_t j = 0; j < m_points.size(); ++j) {
						if (j == a || j == b ||
						    Orient(m_points[a], m_points[b], m_points[j]) != 0) {
							continue;
						}
						auto const& p = m_points[j];
						auto t = (double(p[axis]) - m_points[a][axis]) /
						    (double(m_points[b][axis]) - m_points[a][axis]);
						if (t > 0 && t < 1) {
							if (float(
							        m_points[a][2] + t * (double(m_points[b][2]) - m_points[a][2])
							    ) != p[2]) {
								throw std::invalid_argument{
								    "Terrain control contradicts a constraint height"
								};
							}
							chain.push_back(j);
						}
					}
					std::sort(chain.begin(), chain.end(), [&](auto x, auto y) {
						return m_points[x][axis] < m_points[y][axis];
					});
					for (std::size_t j = 1; j < chain.size(); ++j) {
						Constrain(MakeEdge(chain[j - 1], chain[j]));
					}
				}
			}
			if (generate) {
				BuildPatches(terrain.max_surface_error);
			}
		}
		/** @brief Computes the scalar Bezier control on a directed edge, limiting overshoot at extrema. */
		double EdgeControl(
		    std::size_t a,
		    std::size_t b,
		    std::vector<Gradient> const& gradients
		) const {
			auto const& p = m_points[a];
			auto const& q = m_points[b];
			auto entry = m_edges.find(MakeEdge(a, b));
			if (m_fixed.contains(MakeEdge(a, b)) || entry->second[1] == m_none) {
				return (2.0 * p[2] + q[2]) / 3;
			}
			auto value = p[2] +
			    (gradients[a].x * (double(q[0]) - p[0]) + gradients[a].y * (double(q[1]) - p[1])) /
			        3;
			return std::clamp(value, double(std::min(p[2], q[2])), double(std::max(p[2], q[2])));
		}
		/** @brief Returns the triangular cubic coefficient for a barycentric exponent triple. */
		static double Coefficient(Patch const& patch, int a, int b, int c) noexcept {
			constexpr int powers[10][3]{
			    {3, 0, 0},
			    {0, 3, 0},
			    {0, 0, 3},
			    {2, 1, 0},
			    {1, 2, 0},
			    {2, 0, 1},
			    {1, 0, 2},
			    {0, 2, 1},
			    {0, 1, 2},
			    {1, 1, 1}
			};
			for (std::size_t i = 0; i < 10; ++i) {
				if (powers[i][0] == a && powers[i][1] == b && powers[i][2] == c) {
					return patch.coefficients[i];
				}
			}
			return 0;
		}
		/** @brief Runs one patch index once, parallelizing only when the patch count justifies it. */
		void RunPatchLoop(std::size_t count, std::function<void(std::size_t)> const& body) const;
		/** @brief Fits shared edge tangents and caches cubic patch coefficients once per source update. */
		void BuildPatches(float tolerance) {
			std::vector<Gradient> gradients(m_points.size());
			for (auto const& [edge, neighbors] : m_edges) {
				auto const& a = m_points[edge.a];
				auto const& b = m_points[edge.b];
				auto x = double(b[0]) - a[0], y = double(b[1]) - a[1], z = double(b[2]) - a[2];
				auto w = 1 / (x * x + y * y);
				for (auto index : {edge.a, edge.b}) {
					auto& g = gradients[index];
					g.xx += x * x * w;
					g.xy += x * y * w;
					g.yy += y * y * w;
					g.xz += x * z * w;
					g.yz += y * z * w;
				}
			}
			for (auto& g : gradients) {
				auto determinant = g.xx * g.yy - g.xy * g.xy;
				if (determinant > 1e-12 * g.xx * g.yy) {
					g.x = (g.xz * g.yy - g.yz * g.xy) / determinant;
					g.y = (g.yz * g.xx - g.xz * g.xy) / determinant;
				}
			}
			std::vector<std::size_t> face_patches(m_faces.size(), m_none);
			for (std::size_t i = 0; i < m_faces.size(); ++i) {
				if (m_faces[i].active) {
					face_patches[i] = m_patches.size();
					m_patches.push_back({m_faces[i].vertices});
				}
			}
			auto Fit = [&](std::size_t index) {
				auto& patch = m_patches[index];
				auto [a, b, c] = patch.vertices;
				auto& h = patch.coefficients;
				h = {
				    m_points[a][2],
				    m_points[b][2],
				    m_points[c][2],
				    EdgeControl(a, b, gradients),
				    EdgeControl(b, a, gradients),
				    EdgeControl(a, c, gradients),
				    EdgeControl(c, a, gradients),
				    EdgeControl(b, c, gradients),
				    EdgeControl(c, b, gradients),
				    0
				};
				double edges = 0;
				for (std::size_t i = 3; i < 9; ++i) {
					edges += h[i];
				}
				h[9] = std::clamp(
				    edges / 4 - (h[0] + h[1] + h[2]) / 6,
				    std::min({h[0], h[1], h[2]}),
				    std::max({h[0], h[1], h[2]})
				);
				/** @brief The Bernstein convex hull certifies nearly planar patches without evaluating or subdividing them. */
				std::array<double, 10> plane{
				    h[0],
				    h[1],
				    h[2],
				    (2 * h[0] + h[1]) / 3,
				    (h[0] + 2 * h[1]) / 3,
				    (2 * h[0] + h[2]) / 3,
				    (h[0] + 2 * h[2]) / 3,
				    (2 * h[1] + h[2]) / 3,
				    (h[1] + 2 * h[2]) / 3,
				    (h[0] + h[1] + h[2]) / 3
				};
				double deviation = 0;
				for (std::size_t k = 3; k < 10; ++k) {
					deviation = std::max(deviation, std::abs(h[k] - plane[k]));
				}
				if (deviation <= double(tolerance) / 2) {
					return;
				}
				/** @brief A cubic's Hessian is linear in barycentric coordinates; vertex row sums bound its spectral norm. */
				double curvature = 0;
				for (int k = 0; k < 3; ++k) {
					int u = k == 0, v = k == 1, w = k == 2;
					auto H = [&](int x, int y, int z) {
						return Coefficient(patch, u + x, v + y, w + z);
					};
					auto xx = 6 * (H(0, 2, 0) - 2 * H(1, 1, 0) + H(2, 0, 0));
					auto yy = 6 * (H(0, 0, 2) - 2 * H(1, 0, 1) + H(2, 0, 0));
					auto xy = 6 * (H(0, 1, 1) - H(1, 1, 0) - H(1, 0, 1) + H(2, 0, 0));
					curvature =
					    std::max(curvature, std::max(std::abs(xx), std::abs(yy)) + std::abs(xy));
				}
				/** @brief Fan triangles have reference diameter below sqrt(6)/steps; weighted Taylor variance bounds interpolation error by curvature/steps squared. */
				auto required = std::ceil(std::sqrt(curvature / tolerance));
				if (!std::isfinite(required) || required > 256) {
					throw std::length_error{"Terrain cubic tessellation exceeds 256 radial steps"};
				}
				patch.steps = std::max<std::size_t>(1, static_cast<std::size_t>(required));
			};
			RunPatchLoop(m_patches.size(), Fit);
			/** @brief Adjacent patches share an edge subdivision count but may use different interior rates. */
			std::vector<std::array<std::size_t, 3>> edge_steps(m_patches.size());
			std::vector<std::size_t> offsets(m_patches.size() + 1, 0);
			for (std::size_t i = 0; i < m_patches.size(); ++i) {
				auto const& patch = m_patches[i];
				for (std::size_t k = 0; k < 3; ++k) {
					auto adjacent =
					    m_edges.at(MakeEdge(patch.vertices[k], patch.vertices[(k + 1) % 3]));
					auto steps = patch.steps;
					for (auto face : adjacent) {
						if (face != m_none) {
							steps = std::max(steps, m_patches[face_patches[face]].steps);
						}
					}
					edge_steps[i][k] = steps;
					m_edge_steps.insert_or_assign(
					    MakeEdge(patch.vertices[k], patch.vertices[(k + 1) % 3]),
					    steps
					);
					auto vertices = steps * (2 * patch.steps - 1) * 3;
					if (vertices > 64000000 - offsets[i + 1] ||
					    offsets[i] > 64000000 - offsets[i + 1] - vertices) {
						throw std::length_error{
						    "Terrain mesh exceeds 64 million expanded vertices"
						};
					}
					offsets[i + 1] += vertices;
				}
				if (patch.steps == 1 && edge_steps[i] == std::array<std::size_t, 3>{1, 1, 1}) {
					offsets[i + 1] = 3;
				}
				offsets[i + 1] += offsets[i];
			}
			m_positions.resize(offsets.back() * 3);
			m_uv.resize(offsets.back() * 2);
			RunPatchLoop(m_patches.size(), [&](std::size_t index) {
				auto const& patch = m_patches[index];
				auto cursor = offsets[index];
				auto Emit = [&](std::array<double, 3> weights) {
					auto p = Evaluate(patch, weights);
					for (std::size_t k = 0; k < 3; ++k) {
						m_positions[cursor * 3 + k] = p[k];
					}
					m_uv[cursor * 2] = float(double(p[0]) / m_size + .5);
					m_uv[cursor * 2 + 1] = float(double(p[1]) / m_size + .5);
					++cursor;
				};
				if (patch.steps == 1 && edge_steps[index] == std::array<std::size_t, 3>{1, 1, 1}) {
					Emit({1, 0, 0});
					Emit({0, 1, 0});
					Emit({0, 0, 1});
					return;
				}
				for (std::size_t edge = 0; edge < 3; ++edge) {
					auto count = edge_steps[index][edge];
					for (std::size_t segment = 0; segment < count; ++segment) {
						auto Weights = [&](std::size_t ring, std::size_t endpoint) {
							auto r = double(ring) / patch.steps, t = double(endpoint) / count;
							std::array<double, 3> value{(1 - r) / 3, (1 - r) / 3, (1 - r) / 3};
							value[edge] += r * (1 - t);
							value[(edge + 1) % 3] += r * t;
							return value;
						};
						for (std::size_t ring = 1; ring <= patch.steps; ++ring) {
							Emit(Weights(ring - 1, segment));
							Emit(Weights(ring, segment));
							Emit(Weights(ring, segment + 1));
							if (ring > 1) {
								Emit(Weights(ring - 1, segment));
								Emit(Weights(ring, segment + 1));
								Emit(Weights(ring - 1, segment + 1));
							}
						}
					}
				}
			});
		}
		/** @brief Evaluates one cached cubic patch, using canonical shared-edge arithmetic to avoid rounding cracks. */
		Vector3 Evaluate(Patch const& patch, std::array<double, 3> weights) const noexcept {
			auto const& h = patch.coefficients;
			auto a = weights[0], b = weights[1], c = weights[2];
			double x = 0, y = 0, z = 0;
			for (std::size_t k = 0; k < 3; ++k) {
				x += weights[k] * m_points[patch.vertices[k]][0];
				y += weights[k] * m_points[patch.vertices[k]][1];
			}
			z = h[0] * a * a * a + h[1] * b * b * b + h[2] * c * c * c +
			    3 *
			        (h[3] * a * a * b + h[4] * a * b * b + h[5] * a * a * c + h[6] * a * c * c +
					 h[7] * b * b * c + h[8] * b * c * c) +
			    6 * h[9] * a * b * c;
			for (std::size_t k = 0; k < 3; ++k) {
				if (weights[k] != 0) {
					continue;
				}
				auto p = (k + 1) % 3, q = (k + 2) % 3;
				if (patch.vertices[p] > patch.vertices[q]) {
					std::swap(p, q);
				}
				auto count = m_edge_steps.at(MakeEdge(patch.vertices[p], patch.vertices[q]));
				auto t = std::round(weights[q] * count) / count, s = 1 - t;
				auto const& first = m_points[patch.vertices[p]];
				auto const& last = m_points[patch.vertices[q]];
				x = s * first[0] + t * last[0];
				y = s * first[1] + t * last[1];
				int powers[3]{0, 0, 0};
				powers[p] = 2;
				powers[q] = 1;
				auto h1 = Coefficient(patch, powers[0], powers[1], powers[2]);
				powers[p] = 1;
				powers[q] = 2;
				auto h2 = Coefficient(patch, powers[0], powers[1], powers[2]);
				z = s * s * s * first[2] + 3 * s * s * t * h1 + 3 * s * t * t * h2 +
				    t * t * t * last[2];
				break;
			}
			return {float(x), float(y), float(z)};
		}
		explicit TerrainMesh(float size) :
		    m_points{
		        {-size / 2, -size / 2, 0},
		        {size / 2, -size / 2, 0},
		        {size / 2, size / 2, 0},
		        {-size / 2, size / 2, 0}
		    },
		    m_size{size} {
		}

	public:
		/** @brief Validates archive authoring data without regenerating a mesh that was already restored. */
		static void Validate(Terrain const& terrain, float size) {
			TerrainMesh checked{size};
			checked.Interpolate(terrain, false);
		}
		/** @brief Fits and tessellates constrained cubic terrain once; source data is borrowed only during construction. */
		TerrainMesh(Terrain const& terrain, float size) :
		    TerrainMesh{[&]() {
			    TerrainMesh result{size};
			    result.Interpolate(terrain);
			    return result;
		    }()} {
		}
		/** @brief Borrows exact-sized packed position triples until this mesh is moved or destroyed. */
		std::span<float const> Positions() const& noexcept {
			return m_positions;
		}
		std::span<float const> Positions() const&& = delete;
		/** @brief Borrows UV pairs produced in the same parallel pass as positions. */
		std::span<float const> UV() const& noexcept {
			return m_uv;
		}
		std::span<float const> UV() const&& = delete;
	};
	/** @brief Samples a seeded world-space source into reproducible terrain controls. */
	Terrain GenerateTerrain(
	    std::span<float const, 2> center,
	    float size,
	    TerrainGenerationOptions const& options
	) {
		if (!std::isfinite(options.amplitude) || options.amplitude < 0 ||
		    !std::isfinite(options.wavelength) || options.wavelength <= 0 ||
		    !std::isfinite(options.max_surface_error) || options.max_surface_error <= 0) {
			throw std::invalid_argument{"Invalid terrain generation settings"};
		}
		Terrain result;
		result.max_surface_error = options.max_surface_error;
		if (options.amplitude == 0) {
			return result;
		}
		constexpr double tau = 6.2831853071795864769;
		auto frequency = tau / options.wavelength;
		/** @brief Chooses control spacing from the analytic source curvature; cubic tessellation applies the terrain surface tolerance. */
		auto required = std::ceil(
		    double(size) * frequency *
		    std::sqrt(double(options.amplitude) / options.max_surface_error)
		);
		if (!std::isfinite(required) || required > 512) {
			throw std::length_error{
			    "Terrain generation exceeds 512 subdivisions; increase the surface tolerance"
			};
		}
		auto cells = std::max<std::size_t>(1, static_cast<std::size_t>(required));
		auto seed = options.seed;
		auto Phase = [&]() {
			seed += 0x9e3779b97f4a7c15ULL;
			auto x = seed;
			x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
			x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
			return double((x ^ (x >> 31)) >> 11) * 0x1p-53 * tau;
		};
		auto px = Phase(), py = Phase();
		/** @brief Canonicalize world-space boundaries in double precision so fractional chunk edges share identical heights. */
		auto cx = std::round(double(center[0]) / size), cy = std::round(double(center[1]) / size);
		result.control_points.reserve((cells + 1) * (cells + 1));
		for (std::size_t y = 0; y <= cells; ++y) {
			for (std::size_t x = 0; x <= cells; ++x) {
				auto lx = float((double(x) / cells - 0.5) * size);
				auto ly = float((double(y) / cells - 0.5) * size);
				auto wx = (cx + double(x) / cells - .5) * size;
				auto wy = (cy + double(y) / cells - .5) * size;
				auto height = options.amplitude * 0.5 *
				    (std::sin(wx * frequency + px) + std::sin(wy * frequency + py));
				result.control_points.push_back({lx, ly, float(height)});
			}
		}
		return result;
	}
} // namespace fyuu_engine::world
