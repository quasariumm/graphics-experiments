module;

#include <slang-com-ptr.h>
#include <slang.h>

export module dx_wrapper.external.slang;

export namespace Slang
{
using Slang::ComPtr;
}

export namespace slang
{
// Entry points
using slang::createGlobalSession;
using slang::IGlobalSession;
using slang::ISession;

// Session setup
using slang::CompilerOptionEntry;
using slang::CompilerOptionName;
using slang::CompilerOptionValue;
using slang::CompilerOptionValueKind;
using slang::PreprocessorMacroDesc;
using slang::SessionDesc;
using slang::TargetDesc;

// Compilation objects
using slang::IBlob;
using slang::IComponentType;
using slang::IEntryPoint;
using slang::IMetadata;
using slang::IModule;
using slang::ITypeConformance;

// Reflection
using slang::DeclReflection;
using slang::EntryPointReflection;
using slang::FunctionReflection;
using slang::ProgramLayout;
using slang::ShaderReflection;
using slang::TypeLayoutReflection;
using slang::TypeReflection;
using slang::VariableLayoutReflection;
using slang::VariableReflection;
} // namespace slang

// Global-namespace (C API) types that the slang:: interfaces expose
export {
using ::ISlangBlob;
using ::ISlangUnknown;
using ::slang_createBlob;
using ::SlangCompileTarget;
using ::SlangGlobalSessionDesc;
using ::SlangInt;
using ::SlangMatrixLayoutMode;
using ::SlangResult;
using ::SlangStage;
using ::SlangUInt;
using ::SlangUUID;

// Unscoped enumerators must be exported individually
using ::SLANG_DXBC;
using ::SLANG_DXIL;
using ::SLANG_DXIL_ASM;
using ::SLANG_HLSL;
using ::SLANG_SPIRV;
using ::SLANG_SPIRV_ASM;
using ::SLANG_TARGET_UNKNOWN;
using ::SLANG_TARGET_FLAG_GENERATE_WHOLE_PROGRAM;

using ::SLANG_DEBUG_INFO_LEVEL_MAXIMAL;
using ::SLANG_DEBUG_INFO_LEVEL_MINIMAL;
using ::SLANG_DEBUG_INFO_LEVEL_NONE;
using ::SLANG_DEBUG_INFO_LEVEL_STANDARD;

using ::SLANG_DEBUG_INFO_FORMAT_PDB;

using ::SLANG_OPTIMIZATION_LEVEL_DEFAULT;
using ::SLANG_OPTIMIZATION_LEVEL_HIGH;
using ::SLANG_OPTIMIZATION_LEVEL_MAXIMAL;
using ::SLANG_OPTIMIZATION_LEVEL_NONE;

using ::SLANG_STAGE_AMPLIFICATION;
using ::SLANG_STAGE_COMPUTE;
using ::SLANG_STAGE_DOMAIN;
using ::SLANG_STAGE_FRAGMENT;
using ::SLANG_STAGE_GEOMETRY;
using ::SLANG_STAGE_HULL;
using ::SLANG_STAGE_MESH;
using ::SLANG_STAGE_NONE;
using ::SLANG_STAGE_VERTEX;

using ::SLANG_MATRIX_LAYOUT_COLUMN_MAJOR;
using ::SLANG_MATRIX_LAYOUT_ROW_MAJOR;
}

// Macros can't cross module boundaries; replacements for the common ones
export namespace slang_compat
{
constexpr bool succeeded(SlangResult r) noexcept { return r >= 0; }
constexpr bool failed(SlangResult r) noexcept { return r < 0; }
} // namespace slang_compat
