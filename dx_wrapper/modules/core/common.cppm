module;

export module dx_wrapper.core.common;
import std;
import dx_wrapper.core.log;

/**
 * A nice struct for passing in customised user data to a function
 */
export template <typename T>
struct TypedUserData
{
	TypedUserData()								   = default;
	TypedUserData(const TypedUserData&)			   = default;
	TypedUserData& operator=(const TypedUserData&) = default;
	TypedUserData(TypedUserData&&)				   = default;
	TypedUserData& operator=(TypedUserData&&)	   = default;

	TypedUserData(std::nullptr_t) : m_data{nullptr}, m_size{0} {}
	TypedUserData(const void* data, const size_t size) : m_data{static_cast<const T*>(data)}, m_size{size} {}

	template <typename U>
		requires(!std::is_same_v<std::decay_t<U>, TypedUserData>)
	TypedUserData(const U* data) : m_data{static_cast<const T*>(data)}, m_size{sizeof(U)}
	{}

	template <typename U>
		requires(!std::is_same_v<std::decay_t<U>, TypedUserData> && !std::is_pointer_v<U>)
	TypedUserData(const U& data) : m_data{static_cast<const T*>(&data)}, m_size{sizeof(U)}
	{}

	template <typename U>
	U& As()
	{ return *(U*)m_data; } // Unsafe C-style cast to allow for mutability

	template <typename U>
	const U& As() const
	{ return *static_cast<const U*>(m_data); }

	explicit operator bool() const noexcept { return m_data != nullptr; }

	const T* m_data = nullptr;
	size_t	 m_size = 0;
};

export using UserData = TypedUserData<void>;

export template <typename T>
using WidePointer = TypedUserData<T>;

/*
 * File hashing
 */

static constexpr std::uint64_t fnv_offset = 14695981039346656037ULL;
static constexpr std::uint64_t fnv_prime  = 1099511628211ULL;

export inline std::uint64_t Fnv1A64(const std::string_view& s)
{
	std::uint64_t h = fnv_offset;
	for (const auto c : s)
	{
		h ^= c;
		h *= fnv_prime;
	}
	return h;
}

/*
 * A nice struct for encompassing a range
 */
export template <typename T>
	requires std::three_way_comparable<T>
struct Range
{
	T m_start;
	T m_end;

	constexpr T Size() const noexcept { return m_end - m_start + 1; }

	constexpr Range Clamp(const Range& other) const noexcept
	{ return {.m_start = std::max(m_start, other.m_start), .m_end = std::min(m_end, other.m_end)}; }

	constexpr bool Contains(const T& value) const noexcept { return value >= m_start && value <= m_end; }

	// Unchecked indexing operator
	T operator[](const T localIndex) const { return m_start + localIndex; }
};

export template <typename T>
	requires std::is_integral_v<T>
T NextMultipleOf(T value, T multiple)
{ return (value + multiple - 1) & ~(multiple - 1); }

export template <typename T>
	requires std::is_integral_v<T>
T CeilDiv(T value, T multiple)
{ return (value + multiple - 1) / multiple; }


/// @brief Split all values in a string given a single delimiter
export constexpr std::vector<std::string> SplitStringAll( const std::string& line, const std::string& delimiter )
{
	std::vector<std::string> result;
	std::string              remains = line;

	if (remains.find(delimiter) == std::string::npos)
		return {line};

	while (remains.find(delimiter) != std::string::npos)
	{
		const auto pos = remains.find(delimiter);
		result.push_back(remains.substr(0, pos));
		remains = remains.substr(pos + delimiter.size());
	}

	result.push_back(remains);

	return result;
}

export std::vector<char> ReadFileBinary(const std::filesystem::path& path)
{
	if (!std::filesystem::exists(path))
	{
		Log::Error("File {} not found", path.string());
		return {};
	}
	std::filesystem::create_directories(path.parent_path());
	std::ifstream file(path, std::ios::binary | std::ios::ate);
	auto		  size = file.tellg();
	file.seekg(0);
	std::vector<char> data(size);
	file.read(data.data(), size);
	return data;
}

export void WriteFileBinary(const std::filesystem::path& path, const char* data, size_t size)
{
	std::filesystem::create_directories(path.parent_path());
	std::ofstream file(path, std::ios::binary);
	file.write(data, size);
}

/*
 * Enum operators
 */

#define ENUM_OPERATORS(Type)                                                                                                   \
	inline Type operator|(Type a, Type b) noexcept                                                                             \
	{ return static_cast<Type>(std::to_underlying(a) | std::to_underlying(b)); }                                               \
	inline Type operator&(Type a, Type b) noexcept                                                                             \
	{ return static_cast<Type>(std::to_underlying(a) & std::to_underlying(b)); }                                               \
	inline Type operator^(Type a, Type b) noexcept                                                                             \
	{ return static_cast<Type>(std::to_underlying(a) ^ std::to_underlying(b)); }                                               \
	inline Type	 operator~(Type a) noexcept { return static_cast<Type>(~std::to_underlying(a)); }                              \
	inline Type& operator|=(Type& a, Type b) noexcept { return a = a | b; }                                                    \
	inline Type& operator&=(Type& a, Type b) noexcept { return a = a & b; }                                                    \
	inline Type& operator^=(Type& a, Type b) noexcept { return a = a ^ b; }                                                    \
	inline bool	 HasFlag(Type value, Type flag) noexcept                                                                       \
	{ return (std::to_underlying(value) & std::to_underlying(flag)) == std::to_underlying(flag); }                             \
	inline bool HasAny(Type value, Type flags) noexcept { return (std::to_underlying(value) & std::to_underlying(flags)) != 0; }

/// @brief Helper for use with std::visit
template <class... Ts>
struct Visitor : Ts...
{
	using Ts::operator()...;
};

/// @brief Returns the type name of the passed variable, without the namespaces.
template <typename T>
std::string TypeNameTrimmed(const T&) noexcept
{
	std::string name = typeid(T).name();
	name			 = name.substr(name.find_last_of(':') + 1);
	return name.c_str();
}

/// @brief Returns the type name of the passed type, without the namespaces.
template <typename T>
std::string TypeNameTrimmed() noexcept
{
	std::string name = typeid(T).name();
	name			 = name.substr(name.find_last_of(':') + 1);
	return name.c_str();
}

// Source - https://stackoverflow.com/a/47563100
template <std::size_t N>
struct ForIndex
{
	static constexpr auto value = N;
};

/// @brief A constexpr version of a for loop, can be used to loop over variant types
template <class F, std::size_t... Is>
void ConstFor(F func, std::index_sequence<Is...>)
{ (func(ForIndex<Is>{}), ...); }

template <typename T>
struct is_variant : std::false_type
{};

template <typename... Args>
struct is_variant<std::variant<Args...>> : std::true_type
{};

template <typename T>
inline constexpr bool is_variant_v = is_variant<T>::value;
