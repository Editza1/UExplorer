namespace CUE4Parse.MappingsProvider;

public class TypeMappings
{
    public readonly Dictionary<string, Struct> Types;
    public readonly Dictionary<string, Dictionary<long, string>> Enums;
    /// <summary>Properties restored because the dump had lost their types. Zero for an intact mapping.</summary>
    public int RepairedProperties;

    public TypeMappings(Dictionary<string, Struct> types, Dictionary<string, Dictionary<long, string>> enums)
    {
        Types = types;
        Enums = enums;
    }

    public TypeMappings()
    {
        Types = [];
        Enums = [];
    }
}
