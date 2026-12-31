namespace CUE4Parse.MappingsProvider.Usmap;

public abstract class UsmapTypeMappingsProvider : AbstractTypeMappingsProvider
{
    public CUE4Parse.UE4.Versions.FPackageFileVersion PackageVersion { get; private set; }
    public override TypeMappings? MappingsForGame { get; protected set; } = new();

    public override void Load(string path, StringComparer? comparer = null)
    {
        var usmap = new UsmapParser(path, comparer: comparer);
        PackageVersion = usmap.PackageVersion;
        MappingsForGame = usmap.Mappings;
    }

    public override void Load(byte[] bytes, StringComparer? comparer = null)
    {
        var usmap = new UsmapParser(bytes, comparer: comparer);
        PackageVersion = usmap.PackageVersion;
        MappingsForGame = usmap.Mappings;
    }
}
