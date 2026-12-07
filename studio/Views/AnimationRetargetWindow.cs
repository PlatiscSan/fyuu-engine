using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.Templates;
using Avalonia.Data;
using Avalonia.Layout;
using FyuuStudio.Runtime;
using FyuuStudio.ViewModels;

namespace FyuuStudio.Views;

/// @brief Keeps unresolved, ignored and mapped tracks distinct until the user applies a complete map.
internal sealed class AnimationRetargetWindow : Window {
    private sealed record Destination(string? Name,bool Resolved=true) {
        public override string ToString()=>!Resolved?"Choose a bone…":Name??"Ignore this track";
    }
    private sealed class Track : ObservableObject {
        private Destination _selection;
        public string Name {get;}
        public AnimationChannelKind Kind {get;}
        public Destination[] Choices {get;}
        public string Label=>$"{Kind} · {Name}";
        public string Summary {get;}
        public bool Identity {get;}
        public Destination Selection {get=>_selection;set=>SetProperty(ref _selection,value);}
        public Track(string name,AnimationChannelKind kind,int count,bool identity,Destination selection,Destination[] choices){Name=name;Kind=kind;Summary=$"{count} keys";Identity=identity;_selection=selection;Choices=choices;}
        public override string ToString()=>Name;
    }
    internal AnimationRetargetWindow(AnimationDocument document,IReadOnlyList<AnimationChannel> channels) {
        Title="Retarget animation";Width=760;Height=560;MinWidth=620;MinHeight=400;WindowStartupLocation=WindowStartupLocation.CenterOwner;
        var unresolved=new Destination(null,false);var ignore=new Destination(null);
        var choices=new[]{AnimationChannelKind.Bone,AnimationChannelKind.Morph,AnimationChannelKind.IK}.ToDictionary(Kind=>Kind,Kind=>new[]{unresolved,ignore}.Concat(channels.Where(Channel=>Channel.Kind==Kind&&Channel.Name!=NativePlayer.ObjectTrack).Select(Channel=>Channel.Name).Order(StringComparer.Ordinal).Select(Name=>new Destination(Name))).ToArray());
        var previous=document.Retargeting.ToDictionary(Value=>(Value.Kind,Value.Source));
        Track Row(string name,AnimationChannelKind kind,int count,bool identity){
            var options=choices[kind];var target=previous.TryGetValue((kind,name),out var map)?map.Target:name;
            var selection=map is not null&&target is null?ignore:options.FirstOrDefault(Value=>Value.Name==target)??unresolved;
            return new(name,kind,count,identity,selection,options);
        }
        var boneRows=document.Keys.Where(Key=>Key.Bone!=NativePlayer.ObjectTrack).GroupBy(Key=>Key.Bone).Select(Group=>{
            var keys=Group.ToArray();
            var identity=keys.All(Key=>Key.Translation.LengthSquared()<1e-12f&&MathF.Abs(Key.Rotation.W)>1-1e-6f&&Key.Scale==System.Numerics.Vector3.One);
            return Row(Group.Key,AnimationChannelKind.Bone,keys.Length,identity);
        });
        var morphRows=document.WeightKeys.GroupBy(Key=>Key.Morph).Select(Group=>Row(Group.Key,AnimationChannelKind.Morph,Group.Count(),Group.All(Key=>Key.Weight==0)));
        var ikRows=document.IKKeys.GroupBy(Key=>Key.Bone).Select(Group=>Row(Group.Key,AnimationChannelKind.IK,Group.Count(),Group.All(Key=>Key.Enabled)));
        var rows=boneRows.Concat(morphRows).Concat(ikRows).OrderBy(Row=>Row.Selection.Resolved).ThenBy(Row=>Row.Kind).ThenBy(Row=>Row.Name,StringComparer.Ordinal).ToArray();
        var list=new ListBox{ItemsSource=rows,Margin=new Thickness(0,8)};
        list.ItemTemplate=new FuncDataTemplate<Track>((Row,_)=>{
            if(Row is null){return new TextBlock();}
            var grid=new Grid{ColumnDefinitions=new ColumnDefinitions("*,70,280"),Margin=new Thickness(2,3),DataContext=Row};
            grid.Children.Add(new TextBlock{Text=Row.Label,VerticalAlignment=VerticalAlignment.Center});
            var summary=new TextBlock{Text=Row.Summary,VerticalAlignment=VerticalAlignment.Center,Opacity=.6};Grid.SetColumn(summary,1);grid.Children.Add(summary);
            var choice=new ComboBox{ItemsSource=Row.Choices,HorizontalAlignment=HorizontalAlignment.Stretch,MinHeight=30};
            choice.Bind(ComboBox.SelectedItemProperty,new Binding(nameof(Track.Selection)){Mode=BindingMode.TwoWay});Grid.SetColumn(choice,2);grid.Children.Add(choice);return grid;
        });
        var search=new TextBox{PlaceholderText="Filter source tracks…",Margin=new Thickness(0,10,0,0)};
        search.TextChanged+=(_,_)=>list.ItemsSource=rows.Where(Row=>Row.Name.Contains(search.Text??"",StringComparison.OrdinalIgnoreCase)).ToArray();
        var message=new TextBlock{Text="Choose a target bone or explicitly ignore each track. Original keys remain in the action.",TextWrapping=Avalonia.Media.TextWrapping.Wrap};
        var identityButton=new Button{Content="Ignore unmatched identity tracks"};
        identityButton.Click+=(_,_)=>{foreach(var row in rows.Where(Row=>!Row.Selection.Resolved&&Row.Identity)){row.Selection=ignore;}};
        var ignoreButton=new Button{Content="Ignore remaining unmatched tracks"};
        ignoreButton.Click+=(_,_)=>{foreach(var row in rows.Where(Row=>!Row.Selection.Resolved)){row.Selection=ignore;}};
        var apply=new Button{Content="Apply",IsDefault=true};var cancel=new Button{Content="Cancel",IsCancel=true};
        apply.Click+=(_,_)=>{
            var remaining=rows.Count(Row=>!Row.Selection.Resolved);
            if(remaining>0){message.Text=$"{remaining} tracks still need a target or an explicit Ignore choice.";return;}
            Close(rows.Where(Row=>Row.Selection.Name!=Row.Name).Select(Row=>new AnimationRetargetBinding(Row.Name,Row.Selection.Name,Row.Kind)).ToArray());
        };
        cancel.Click+=(_,_)=>Close(null);
        var footer=new StackPanel{Spacing=10};footer.Children.Add(new StackPanel{Orientation=Orientation.Horizontal,Spacing=8,Children={identityButton,ignoreButton}});
        footer.Children.Add(new StackPanel{Orientation=Orientation.Horizontal,Spacing=8,HorizontalAlignment=HorizontalAlignment.Right,Children={cancel,apply}});
        var header=new StackPanel{Children={message,search}};var panel=new DockPanel{Margin=new Thickness(18)};
        DockPanel.SetDock(header,Dock.Top);DockPanel.SetDock(footer,Dock.Bottom);panel.Children.Add(header);panel.Children.Add(footer);panel.Children.Add(list);Content=panel;
    }
}
