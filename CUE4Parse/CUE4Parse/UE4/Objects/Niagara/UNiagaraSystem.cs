using CUE4Parse.MappingsProvider;
using CUE4Parse.UE4.Assets.Objects;
using CUE4Parse.UE4.Assets.Objects.Properties;
using CUE4Parse.UE4.Assets.Objects.Unversioned;
using CUE4Parse.UE4.Assets.Exports.Niagara;
using CUE4Parse.UE4.Exceptions;
using CUE4Parse.UE4.Objects.UObject;
using CUE4Parse.UE4.Assets.Readers;
using CUE4Parse.UE4.Versions;
using Newtonsoft.Json;

namespace CUE4Parse.UE4.Objects.Niagara
{
    public class UNiagaraSystem : Assets.Exports.UObject
    {
        public List<FStructFallback> NiagaraEmitterCompiledDataStructs;

        public override void Deserialize(FAssetArchive Ar, long validPos)
        {
            if (NiagaraOptionalEditorTypeMappings.IsOptionalEditorArchive(Ar))
            {
                if (Ar.HasUnversionedProperties)
                    DeserializeOptionalEmitterHandlePrefix(Ar, validPos);
                else
                {
                    base.Deserialize(Ar, validPos);
                    Ar.Position = validPos;
                }
                return;
            }
            base.Deserialize(Ar, validPos);

            if (FNiagaraCustomVersion.Get(Ar) >= FNiagaraCustomVersion.Type.ChangeEmitterCompiledDataToSharedRefs)
            {
                var emitterCompiledDataNum = Ar.Read<int>();

                NiagaraEmitterCompiledDataStructs = new List<FStructFallback>();
                for (var emitterIndex = 0; emitterIndex < emitterCompiledDataNum; ++emitterIndex)
                {
                    NiagaraEmitterCompiledDataStructs.Add(new FStructFallback(Ar, "NiagaraEmitterCompiledData"));
                }
            }
        }

        // Selected only for a job whose runtime emitter handles failed identity preflight.
        // Optional NiagaraSystem roots can have a non-reflected generated serializer tail;
        // read no farther than EmitterHandles, then skip the remaining body entirely.
        // If the active build mapping cannot decode this prefix, fail closed without
        // substituting guessed emitters or changing ordinary successful system imports.
        private void DeserializeOptionalEmitterHandlePrefix(FAssetArchive ar, long validPos)
        {
            if (Class?.Object?.Value is not UStruct struc)
                throw new ParserException(ar, "Optional NiagaraSystem has no resolved UStruct class");

            Struct? mapping = null;
            if (NiagaraOptionalEditorTypeMappings.TryResolve(ar, struc.Name, out var editorMapping))
                mapping = editorMapping;
            else if (struc is UScriptClass)
                ar.Owner!.Mappings?.Types.TryGetValue(struc.Name, out mapping);
            else
                mapping = new SerializedStruct(ar.Owner!.Mappings, struc);
            if (mapping is null)
                throw new ParserException(ar, $"No active mapping for optional NiagaraSystem '{struc.Name}'");

            var cutoff = -1;
            var count = mapping.CountProperties(includeSuper: true);
            for (var i = 0; i < count; ++i)
                if (mapping.TryGetValue(i, out var info) &&
                    info.Name.Equals("EmitterHandles", StringComparison.OrdinalIgnoreCase))
                {
                    cutoff = i;
                    break;
                }
            if (cutoff < 0)
                throw new ParserException(ar, "Optional NiagaraSystem active mapping has no EmitterHandles property");

            Properties = [];
            var header = new FUnversionedHeader(ar);
            if (header.HasValues)
            {
                using var it = new FIterator(header);
                do
                {
                    var (index, nonZero) = it.Current;
                    if (index > cutoff)
                        break;
                    if (!mapping.TryGetValue(index, out var info))
                    {
                        if (nonZero)
                            throw new ParserException(ar, $"Unknown optional NiagaraSystem prefix property slot {index} before EmitterHandles");
                        continue;
                    }
                    var tag = new FPropertyTag(ar, info, nonZero ? ReadType.NORMAL : ReadType.ZERO);
                    if (tag.Tag is not null || !nonZero)
                        Properties.Add(tag);
                    else
                        throw new ParserException(ar, $"Could not decode optional NiagaraSystem prefix '{info.Name}'");
                } while (it.MoveNext());
            }
            ar.Position = validPos;
        }

        protected internal override void WriteJson(JsonWriter writer, JsonSerializer serializer)
        {
            base.WriteJson(writer, serializer);

            if (NiagaraEmitterCompiledDataStructs is { Count: > 0 })
            {
                writer.WritePropertyName("EmitterCompiledStructs");
                serializer.Serialize(writer, NiagaraEmitterCompiledDataStructs);
            }
        }
    }
}
