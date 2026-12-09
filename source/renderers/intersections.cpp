#include "intersections.h"

namespace gfx
{
	//--- Intersection Tests ---
	[[maybe_unused]]
	bool HitTestSphere(const Sphere& sphere, const Ray& ray,
		RayHitRecord& hit_record, const bool ignore_hit_record, bool reverse_culling)
	{

		//using geometric solution
		const Vector3 L{ sphere.origin - ray.origin };
		const float t_ca{ Vector3::Dot(L, ray.direction) };
		const float od2{ Vector3::Dot(L,L) - t_ca * t_ca };
		if (od2 > sphere.radius * sphere.radius)
			return false;
		const float t_hc{ std::sqrt(sphere.radius * sphere.radius - od2) };
		const float t0{ t_ca - t_hc };
		const float t1{ t_ca + t_hc };
		const float& t{ !reverse_culling ? t0 : t1 };
		//const Vector3 p{ ray.origin + t0 * ray.direction }; //p is intersection point

		if (t < ray.min || t > ray.max) return false;
		if (!ignore_hit_record)
		{
			hit_record.t = t;
			hit_record.ray = ray;
		}
		return true;
	}

	[[maybe_unused]]
	bool HitTestPlane(const Plane& plane, const Ray& ray,
		RayHitRecord& hit_record, const bool ignore_hit_record, bool reverse_culling)
	{
		Vector3 n{ plane.normal };
		if (reverse_culling) n = -n;
		const float n_dot_r{ Vector3::Dot(ray.direction, n) };
		if (std::abs(n_dot_r) < 1e-6f) return false; // ray is parallel to plane


		if (!plane.double_sided && n_dot_r >= 0.f) return false; // backface culling

		const float t{ Vector3::Dot(plane.origin - ray.origin, n) / n_dot_r };

		if (t < ray.min || t > ray.max) return false; // if the plane is behind

		if (!plane.half_extent.has_value()) // if we have an infinite plane
		{
			if (!ignore_hit_record)
			{
				hit_record.ray = ray;
				hit_record.t = t;
			}
			return true;
		}
		else //finite plane bounds check
		{
			const Vector3 p{ ray.origin + ray.direction * t }; //intersection point
			const Vector3 op{ p - plane.origin }; //origin to intersect
			const Vector3 b{ Vector3::Cross(n, plane.tangent) };//accounting for rotation
			const float t2{ Vector3::Dot(op,plane.tangent) }; //horizontal distance intersection to origin
			const float b2{ Vector3::Dot(op,b) }; //vertical distance intersection to origin

			const Vector2& half_extent{ plane.half_extent.value() };
			if (std::abs(t2) > half_extent.x || std::abs(b2) > half_extent.y) return false;

			if (!ignore_hit_record)
			{
				hit_record.ray = ray;
				hit_record.t = t;
			}
			return true;
		}
	}

	bool CullTriangle(const Vector3& normal, const Vector3& ray_direction, CullMode cull_mode, bool reverse_culling)
	{
		if (cull_mode == CullMode::kNoCulling) return false;
		const float n_dot_v{ Vector3::Dot(normal, ray_direction) };
		if (std::abs(n_dot_v) < std::numeric_limits<float>::epsilon()) return true; //parallel
		if (reverse_culling)
		{
			if (cull_mode == CullMode::kBackFaceCulling) cull_mode = CullMode::kFrontFaceCulling;
			else if (cull_mode == CullMode::kFrontFaceCulling) cull_mode = CullMode::kBackFaceCulling;
		}
		if (cull_mode == CullMode::kBackFaceCulling && n_dot_v > 0) return true;
		if (cull_mode == CullMode::kFrontFaceCulling && n_dot_v < 0) return true;
		return false;
	}

	[[maybe_unused]]
	bool HitTestTriangle(const Triangle& triangle, const Ray& ray,
		RayHitRecord& hit_record, const bool ignore_hit_record, const bool reverse_culling)
	{
		if (CullTriangle(triangle.normal, ray.direction, triangle.cull_mode, reverse_culling)) return false;

		//möller trumbone
		const Vector3 e1{ triangle.v1 - triangle.v0 };
		const Vector3 e2{ triangle.v2 - triangle.v0 };

		const Vector3 h{ Vector3::Cross(ray.direction , e2) };
		const float det{ Vector3::Dot(h, e1) };
		if (det == 0.f) return false;
		const float inv_det{ 1.f / det };
		const Vector3 s{ ray.origin - triangle.v0 };

		const float u{ Vector3::Dot(s, h) * inv_det };
		if (u < 0 || u > 1) return false;

		const Vector3 q{ Vector3::Cross(s, e1) };
		const float v{ Vector3::Dot(ray.direction, q) * inv_det };
		if (v < 0 || (u + v) > 1) return false;

		const float t{ Vector3::Dot(e2,q) * inv_det };
		if (t < ray.min || t > ray.max) return false;

		if (!ignore_hit_record)
		{
			hit_record.t = t;
			hit_record.ray = ray;
			hit_record.barycentric_coordinates = { u,v };
		}
		return true;


		//first method
	/*
			const float t{ Vector3::Dot(triangle.v0 - ray.origin, triangle.normal) / n_dot_v };

			if (t < ray.min || t > ray.max) return false;
			const Vector3 p{ ray.origin + ray.direction * t };

			const std::array<const Vector3*, 3> vertices{ &triangle.v0, &triangle.v1, &triangle.v2 };
			std::array<float, 3> signed_areas_triangle{};
			for (size_t idx{ 0 }; idx < vertices.size(); ++idx)
			{
				const int next_idx{ static_cast<int>((idx + 1) % vertices.size()) };
				const Vector3 e{ *vertices[next_idx] - *vertices[idx] };
				const Vector3 vp{ p - *vertices[idx] };
				const Vector3 e_cross_p{ Vector3::Cross(e, vp) };
				if (Vector3::Dot(e_cross_p, triangle.normal) < 0) return false;
				if (!ignore_hit_record) signed_areas_triangle[static_cast<int>((idx + 2) % vertices.size())] = (e_cross_p.Magnitude() / 2);
			}

			if (!ignore_hit_record)
			{
				hit_record.ray = ray;
				hit_record.t = t;
				//for barycentric coords, storing u (belong to v1), and v (belong to v2)
				const float area{ Vector3::Cross(triangle.v0, triangle.v1).Magnitude() / 2 };
				hit_record.barycentric_coordinates = Vector2{ signed_areas_triangle[1] / area, signed_areas_triangle[2] / area };
			}
			return true*/
	}

	[[maybe_unused]]
	bool HitTestTriangleMesh(const TriangleMesh& triangle_mesh, const Ray& ray,
		RayHitRecord& hit_record, const bool ignore_hit_record, const bool reverse_culling)
	{
		Vector3 tinybvh_ray_origin{ ray.origin + ray.min * ray.direction };
		tinybvh::Ray r(
			tinybvh::bvhvec3(tinybvh_ray_origin.x, tinybvh_ray_origin.y, tinybvh_ray_origin.z),
			tinybvh::bvhvec3(ray.direction.x, ray.direction.y, ray.direction.z),
			ray.max - ray.min);
		triangle_mesh.bvh_data->bvh.Intersect(r);
		const float t{ r.hit.t + ray.min };
		if (t < ray.max && t >= ray.min)
		{
			const uint32_t prim{ r.hit.prim };
			const Vector3 v0{ triangle_mesh.vertices[triangle_mesh.indices[3 * prim]].position };
			const Vector3 v1{ triangle_mesh.vertices[triangle_mesh.indices[3 * prim + 1]].position };
			const Vector3 v2{ triangle_mesh.vertices[triangle_mesh.indices[3 * prim + 2]].position };
			const Vector3 face_normal{ Vector3::Cross(v1 - v0, v2 - v0).Normalized() };
			if (CullTriangle(face_normal, ray.direction, triangle_mesh.cull_mode, reverse_culling))
			{
				const Ray next_ray{ ray.origin + t * ray.direction, ray.direction, 1e-4f, ray.max - t };
				const bool hit{ HitTestTriangleMesh(triangle_mesh, next_ray, hit_record, ignore_hit_record, reverse_culling) };
				if (hit && !ignore_hit_record)
				{
					hit_record.t += t;
					hit_record.ray = ray;
				}
				return hit;
			}
			// r.hit.t, r.hit.u, r.hit.v, r.hit.prim
			if (!ignore_hit_record)
			{
				hit_record.t = t;
				hit_record.ray = ray;
				hit_record.vertex_indices = {
					triangle_mesh.indices[3 * r.hit.prim],
					triangle_mesh.indices[3 * r.hit.prim + 1],
					triangle_mesh.indices[3 * r.hit.prim + 2]
				};
				hit_record.barycentric_coordinates = Vector2{ r.hit.u, r.hit.v };
			}
			return true;
		}
		return false;
	}

	[[maybe_unused]]
	bool HitTestAABB(const AABB& aabb, const Ray& ray)
	{
		float tmin{ ray.min };
		float tmax{ ray.max };

		const auto update_axis = [&](const float origin,
			const float direction,
			const float min_bound,
			const float max_bound)
			{
				if (direction == 0.f)
					return origin >= min_bound && origin <= max_bound;

				float t0{ (min_bound - origin) / direction };
				float t1{ (max_bound - origin) / direction };

				if (t0 > t1)
					std::swap(t0, t1);

				tmin = std::max(tmin, t0);
				tmax = std::min(tmax, t1);

				return tmin <= tmax;
			};

		return update_axis(ray.origin.x, ray.direction.x, aabb.min.x, aabb.max.x)
			&& update_axis(ray.origin.y, ray.direction.y, aabb.min.y, aabb.max.y)
			&& update_axis(ray.origin.z, ray.direction.z, aabb.min.z, aabb.max.z);

	}

	bool SceneClosestHitTest(const Scene* scene, const Ray& ray, RayHitRecord& closest_hit, bool ignore_record, bool reverse_culling)
	{
		const bool culling_flag{ reverse_culling || ignore_record };

		bool did_hit_anything{ false };
		Ray search_ray{ ray };
		for (int object_index{}; object_index < scene->objects.size(); ++object_index)
		{
			const SceneObject& object{ scene->objects[object_index] };
			const Primitive* prim{ scene->primitives_factory.Get(object.primitive_index) };
			if (prim == nullptr) continue;
			const Ray& transformed_ray{
				object.instance_transformation.has_value() ?
				object.instance_transformation->TransformRay(search_ray) :
				search_ray
			};

			if (prim->bounding_box.has_value())
			{
				if (!HitTestAABB(prim->bounding_box.value(), transformed_ray)) continue;
			}

			RayHitRecord candidate_closest_hit{};
			bool did_hit{ false };
			switch (prim->type)
			{
			case PrimitiveType::kSphere:
			{
				const Sphere* sphere{ scene->primitives_factory.GetAs<Sphere>(object.primitive_index) };
				did_hit = HitTestSphere(*sphere, transformed_ray, candidate_closest_hit, ignore_record, culling_flag);
				break;
			}
			case PrimitiveType::kPlane:
			{
				const Plane* plane{ scene->primitives_factory.GetAs<Plane>(object.primitive_index) };
				did_hit = HitTestPlane(*plane, transformed_ray, candidate_closest_hit, ignore_record, culling_flag);
				break;
			}
			case PrimitiveType::kTriangle:
			{
				const Triangle* triangle{ scene->primitives_factory.GetAs<Triangle>(object.primitive_index) };
				did_hit = HitTestTriangle(*triangle, transformed_ray, candidate_closest_hit, ignore_record, culling_flag);
				break;
			}
			case PrimitiveType::kTriangleMesh:
			{
				const TriangleMesh* triangle_mesh{ scene->primitives_factory.GetAs<TriangleMesh>(object.primitive_index) };
				did_hit = HitTestTriangleMesh(*triangle_mesh, transformed_ray, candidate_closest_hit, ignore_record, culling_flag);
				break;
			}
			}
			if (did_hit) did_hit_anything = true;
			if (did_hit && candidate_closest_hit.t < closest_hit.t && !ignore_record)
			{
				closest_hit = candidate_closest_hit;
				closest_hit.object_index = object_index;
				search_ray.max = candidate_closest_hit.t;
			}
		}
		return did_hit_anything;
	}

}