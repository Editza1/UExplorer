using System;
using System.Linq;
using CUE4Parse.UE4.Assets.Objects;
using CUE4Parse.UE4.Assets.Utils;
using CUE4Parse.UE4.Readers;
using CUE4Parse.UE4.Versions;

namespace CUE4Parse.UE4.Assets.Exports.Material
{
    [StructFallback]
    public class FMaterialInstanceBasePropertyOverrides
    {
        public readonly bool bOverride_OpacityMaskClipValue;
        public readonly float OpacityMaskClipValue;
        public readonly bool bOverride_BlendMode;
        public readonly EBlendMode BlendMode;
        public readonly bool bOverride_ShadingModel;
        public readonly EMaterialShadingModel ShadingModel;
        public readonly bool HasShadingModel;
        public readonly bool bOverride_TwoSided;
        public readonly bool TwoSided;
        public readonly bool bOverride_DitheredLODTransition;
        public readonly bool DitheredLODTransition;
        public readonly uint bOverride_UsageFlags;
        public readonly uint UsageFlags;
        public readonly string[] UnsupportedEnabledOverrideFields;

        public FMaterialInstanceBasePropertyOverrides(FStructFallback fallback)
        {
            bOverride_OpacityMaskClipValue = fallback.GetOrDefault<bool>(nameof(bOverride_OpacityMaskClipValue));
            OpacityMaskClipValue = fallback.GetOrDefault<float>(nameof(OpacityMaskClipValue));
            bOverride_BlendMode = fallback.GetOrDefault<bool>(nameof(bOverride_BlendMode));
            BlendMode = fallback.GetOrDefault<EBlendMode>(nameof(BlendMode));
            bOverride_ShadingModel = fallback.GetOrDefault<bool>(nameof(bOverride_ShadingModel));
            HasShadingModel = fallback.TryGetValue(out EMaterialShadingModel shadingModel, nameof(ShadingModel));
            ShadingModel = HasShadingModel ? shadingModel : default;
            bOverride_TwoSided = fallback.GetOrDefault<bool>(nameof(bOverride_TwoSided));
            TwoSided = fallback.GetOrDefault("TwoSided", fallback.GetOrDefault<bool>("bTwoSided"));
            bOverride_DitheredLODTransition = fallback.GetOrDefault<bool>(nameof(bOverride_DitheredLODTransition));
            DitheredLODTransition = fallback.GetOrDefault(
                nameof(DitheredLODTransition),
                fallback.GetOrDefault<bool>("bDitheredLODTransition"));
            bOverride_UsageFlags = fallback.GetOrDefault<uint>(nameof(bOverride_UsageFlags));
            UsageFlags = fallback.GetOrDefault<uint>(nameof(UsageFlags));
            var supportedOverrideFields = new[]
            {
                nameof(bOverride_OpacityMaskClipValue),
                nameof(bOverride_BlendMode),
                nameof(bOverride_ShadingModel),
                nameof(bOverride_TwoSided),
                nameof(bOverride_DitheredLODTransition),
                nameof(bOverride_UsageFlags)
            };
            UnsupportedEnabledOverrideFields = fallback.Properties
                .Select(property => property.Name.Text)
                .Where(name => name.StartsWith("bOverride_", StringComparison.Ordinal))
                .Where(name => !supportedOverrideFields.Contains(name, StringComparer.Ordinal))
                .Where(name => IsOverrideFlagEnabled(fallback, name))
                .Distinct(StringComparer.Ordinal)
                .OrderBy(name => name, StringComparer.Ordinal)
                .ToArray();
        }

        private static bool IsOverrideFlagEnabled(FStructFallback fallback, string propertyName)
        {
            var property = fallback.Properties.FirstOrDefault(x =>
                x.Name.Text.Equals(propertyName, StringComparison.Ordinal));
            return property?.Tag?.GenericValue switch
            {
                bool value => value,
                byte value => value != 0,
                sbyte value => value != 0,
                short value => value != 0,
                ushort value => value != 0,
                int value => value != 0,
                uint value => value != 0,
                long value => value != 0,
                ulong value => value != 0,
                float value => Math.Abs(value) > float.Epsilon,
                double value => Math.Abs(value) > double.Epsilon,
                decimal value => value != decimal.Zero,
                _ => false
            };
        }

        public FMaterialInstanceBasePropertyOverrides(FArchive Ar)
        {
            UnsupportedEnabledOverrideFields = Array.Empty<string>();
            _ = Ar.ReadBoolean(); // bOverrideBaseProperties_DEPRECATED
            var hasPropertyOverrides = Ar.ReadBoolean();
            if (!hasPropertyOverrides)
                return;

            bOverride_OpacityMaskClipValue = Ar.ReadBoolean();
            OpacityMaskClipValue = Ar.Read<float>();

            if (Ar.Ver >= EUnrealEngineObjectUE4Version.MATERIAL_INSTANCE_BASE_PROPERTY_OVERRIDES_PHASE_2)
            {
                bOverride_BlendMode = Ar.ReadBoolean();
                BlendMode = (EBlendMode) Ar.Read<byte>();
                bOverride_ShadingModel = Ar.ReadBoolean();
                ShadingModel = (EMaterialShadingModel) Ar.Read<byte>();
                HasShadingModel = true;
                bOverride_TwoSided = Ar.ReadBoolean();
                TwoSided = Ar.ReadBoolean();
            }

            if (Ar.Ver >= EUnrealEngineObjectUE4Version.MATERIAL_INSTANCE_BASE_PROPERTY_OVERRIDES_DITHERED_LOD_TRANSITION)
            {
                bOverride_DitheredLODTransition = Ar.ReadBoolean();
                DitheredLODTransition = Ar.ReadBoolean();
            }
        }
    }
}
