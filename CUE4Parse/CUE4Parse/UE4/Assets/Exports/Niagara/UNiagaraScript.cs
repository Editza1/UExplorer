using CUE4Parse.MappingsProvider;
using CUE4Parse.UE4.Assets.Objects;
using CUE4Parse.UE4.Assets.Objects.Properties;
using CUE4Parse.UE4.Assets.Objects.Unversioned;
using CUE4Parse.UE4.Assets.Readers;
using CUE4Parse.UE4.Exceptions;
using CUE4Parse.UE4.Objects.UObject;
using CUE4Parse.UE4.Versions;
using CUE4Parse.UE4.Shaders;
using Newtonsoft.Json;

namespace CUE4Parse.UE4.Assets.Exports.Niagara;

public class UNiagaraScript : UNiagaraScriptBase
{
    public FNiagaraShaderScript[]? LoadedScriptResources;

    public override void Deserialize(FAssetArchive Ar, long validPos)
    {
        // Optional Niagara editor-data packages duplicate UNiagaraScript with both authoring
        // state and destination-specific VM/cache state. Full UObject decoding is intentionally
        // unsafe here (the first 0.8.0 attempt reached CachedScriptVMId and failed on editor-layout
        // differences). For cooked editor archives Niagara's own Serialize() may prune scalar rapid-
        // iteration values from RapidIterationParameters and preserve the unmodified authoring store
        // in RapidIterationParametersCookedEditorCache. Read through that cache, then stop before
        // VersionToOpenInEditor / execution / VM state. The recipe layer performs the same semantic
        // restore that Unreal does when loading a cooked package in an editor build.
        if (NiagaraOptionalEditorTypeMappings.IsOptionalEditorArchive(Ar) && Ar.HasUnversionedProperties)
        {
            DeserializeOptionalEditorAuthoringPrefix(Ar, validPos);
            return;
        }

        base.Deserialize(Ar, validPos);

        if (Ar.Position == validPos)
            return;

        if (Ar is { Game: >= GAME_UE4_25, Owner.Provider.ReadShaderMaps: true })
        {
            try
            {
                LoadedScriptResources = Ar.ReadArray(() => new FNiagaraShaderScript(Ar));
                ResolveSharedShaderCode();
            }
            finally
            {
                Ar.Position = validPos;
            }
        }
        else
        {
            Ar.Position = validPos;
        }
    }

    private void DeserializeOptionalEditorAuthoringPrefix(FAssetArchive Ar, long validPos)
    {
        if (Class == null)
            throw new ParserException(Ar, "Optional NiagaraScript has unversioned properties but no class");
        if (Class.Object?.Value is not UStruct struc)
            throw new ParserException(Ar, "Optional NiagaraScript class is not a UStruct");

        Struct? propMappings = null;
        // The ordinary Fortnite runtime/mobile mapping truncates UNiagaraScript before the
        // editor-authored version fields. Optional .o archives must consult an archive-scoped
        // compatibility profile when one exists; otherwise the active provider mapping is used.
        if (NiagaraOptionalEditorTypeMappings.TryResolve(Ar, struc.Name, out var optionalEditorMappings))
            propMappings = optionalEditorMappings;
        else if (struc is UScriptClass)
            Ar.Owner!.Mappings?.Types.TryGetValue(struc.Name, out propMappings);
        else
            propMappings = new SerializedStruct(Ar.Owner!.Mappings, struc);

        if (propMappings == null)
            throw new ParserException(Ar, $"Missing prop mappings for optional NiagaraScript type {struc.Name}");

        var authoringCutoff = FindSchemaIndex(propMappings, "RapidIterationParametersCookedEditorCache");
        if (authoringCutoff < 0)
        {
            throw new ParserException(
                Ar,
                $"Optional NiagaraScript mapping '{struc.Name}' has no RapidIterationParametersCookedEditorCache property; cannot recover cooked-editor rapid-iteration authoring values safely");
        }

        Properties = [];
        var header = new FUnversionedHeader(Ar);
        if (!header.HasValues)
        {
            Ar.Position = validPos;
            return;
        }

        using var it = new FIterator(header);
        do
        {
            var (schemaIndex, isNonZero) = it.Current;
            if (schemaIndex > authoringCutoff)
                break;

            if (!propMappings.TryGetValue(schemaIndex, out var propertyInfo))
            {
                if (isNonZero)
                {
                    throw new ParserException(
                        Ar,
                        $"{struc.Name}: Unknown authoring-prefix property with value {schemaIndex}. " +
                        $"Can't safely advance through RapidIterationParametersCookedEditorCache (serialized {Properties.Count} properties until now)");
                }
                continue;
            }

            var tag = new FPropertyTag(Ar, propertyInfo, isNonZero ? ReadType.NORMAL : ReadType.ZERO);
            if (tag.Tag != null || !isNonZero)
            {
                Properties.Add(tag);
            }
            else
            {
                throw new ParserException(
                    Ar,
                    $"{struc.Name}: Failed to serialize authoring-prefix property {propertyInfo.MappingType.Type} {propertyInfo.Name}. " +
                    $"Can't safely recover RapidIterationParametersCookedEditorCache (serialized {Properties.Count} properties until now)");
            }
        } while (it.MoveNext());

        // The remaining bytes are deliberately ignored. They begin after the cooked-editor RI
        // cache and continue into transient/editor-selection fields, execution stores, VM ids,
        // compiled data and other source-build-generated payloads that UE5.8 must regenerate.
        Ar.Position = validPos;
    }

    private static int FindSchemaIndex(Struct mappings, string propertyName)
    {
        var count = mappings.CountProperties(includeSuper: true);
        for (var index = 0; index < count; index++)
        {
            if (mappings.TryGetValue(index, out var propertyInfo) &&
                propertyInfo.Name.Equals(propertyName, StringComparison.OrdinalIgnoreCase))
                return index;
        }
        return -1;
    }


    private void ResolveSharedShaderCode()
    {
        var provider = Owner?.Provider;
        if (provider is null || LoadedScriptResources is not { Length: > 0 })
            return;

        foreach (var resource in LoadedScriptResources)
        {
            var shaderMap = resource.RenderingThreadShaderMap;
            if (shaderMap is null || shaderMap.Code is not null || shaderMap.ResolvedSharedCode is not null || shaderMap.ResourceHash is not { } resourceHash)
                continue;

            if (FSharedShaderCodeResolver.TryResolve(provider, resourceHash, out var resolved, out var diagnostic))
            {
                shaderMap.ResolvedSharedCode = resolved;
                shaderMap.SharedCodeResolutionError = null;
            }
            else
            {
                shaderMap.SharedCodeResolutionError = diagnostic;
            }
        }
    }

    protected internal override void WriteJson(JsonWriter writer, JsonSerializer serializer)
    {
        base.WriteJson(writer, serializer);

        if (LoadedScriptResources is { Length: > 0 })
        {
            writer.WritePropertyName(nameof(LoadedScriptResources));
            serializer.Serialize(writer, LoadedScriptResources);
        }
    }
}
