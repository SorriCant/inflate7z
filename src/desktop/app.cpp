#include "../target.hpp"
#include "jobs.hpp"
#include <chrono>
#include <future>
#include <map>
#include <sstream>
#include <wx/artprov.h>
#include <wx/dnd.h>
#include <wx/filename.h>
#include <wx/listctrl.h>
#include <wx/progdlg.h>
#include <wx/simplebook.h>
#include <wx/stdpaths.h>
#include <wx/timer.h>
#include <wx/wx.h>

using desk::fs::path;
namespace fs = std::filesystem;
using desk::Format;
static wxString ui(const std::string &s) { return wxString::FromUTF8(s); }
static std::string utf8(const wxString &s) { return s.ToStdString(wxConvUTF8); }
static path pathOf(const wxString &s) { return fs::u8path(utf8(s)); }
static wxString label(const path &p) { return ui(p.u8string()); }
static wxString bytes(uint64_t n) {
  static const char *unit[] = {"B", "KiB", "MiB", "GiB", "TiB", "PiB", "EiB"};
  double v = static_cast<double>(n);
  unsigned i = 0;
  while (v >= 1024 && i < 6) {
    v /= 1024;
    ++i;
  }
  if (!i)
    return ui(std::to_string(n) + " B");
  return wxString::Format("%.2f ", v) + unit[i];
}
static desk::Tools engines() {
  auto dir = pathOf(wxStandardPaths::Get().GetExecutablePath()).parent_path();
#ifdef _WIN32
  return {dir / "engine/7z.exe", dir / "inflate7z-cli.exe"};
#elif defined(__APPLE__)
  auto helpers = dir.parent_path() / "Helpers";
  return {helpers / "7zz", helpers / "inflate7z"};
#else
  return {dir / "engine/7zz", dir / "inflate7z"};
#endif
}
static bool archiveName(const path &p) {
  auto ext = label(p.extension()).Lower();
  return ext == ".zip" || ext == ".7z" || ext == ".rar" || ext == ".tar" ||
         ext == ".gz" || ext == ".tgz";
}
class Drop : public wxFileDropTarget {
  std::function<void(std::vector<path>)> accept;

public:
  explicit Drop(decltype(accept) callback) : accept(std::move(callback)) {}
  bool OnDropFiles(wxCoord, wxCoord, const wxArrayString &names) override {
    std::vector<path> files;
    for (auto &n : names)
      files.push_back(pathOf(n));
    accept(std::move(files));
    return true;
  }
};
class NewArchiveDialog : public wxDialog {
  wxListBox *items;
  wxChoice *format, *setting;
  wxTextCtrl *name, *directory, *targetText;
  wxStaticText *targetLabel;
  int lastChoice = -1;
  wxString saved[4] = {wxS("4000"), wxS("10 MiB"), wxS("2000,4000"), wxS("1")};
  std::string manualPlan;
  wxStaticText *summary, *settingLabel;
  wxButton *submit;
  std::vector<path> sources;
  int lastFormat = -1;
  bool editedName = false;
  const std::vector<std::string> extensions = {".zip", ".7z", ".tar.gz", ".7z"};
  void add(std::vector<path> files) {
    for (auto &p : files)
      if (std::find(sources.begin(), sources.end(), p) == sources.end())
        sources.push_back(fs::absolute(p));
    items->Clear();
    for (auto &p : sources)
      items->Append(label(p));
    if (directory->IsEmpty() && !sources.empty())
      directory->ChangeValue(label(sources[0].parent_path()));
    refresh();
  }
  void refresh() {
    const int mode = format->GetSelection();
    if (mode != lastFormat) {
      setting->Clear();
      if (mode == 3) {
        for (auto t : {wxS("最终倍率"), wxS("最终大小"), wxS("逐层倍率"),
                       wxS("经典 DEFLATE")})
          setting->Append(t);
        settingLabel->SetLabel(wxS("设置方式"));
      } else {
        for (auto text : {wxS("快速"), wxS("标准"), wxS("最高")})
          setting->Append(text);
        settingLabel->SetLabel(wxS("压缩级别"));
      }
      setting->SetSelection(mode == 3 ? 0 : 1);
      if (editedName && lastFormat >= 0) {
        auto old = name->GetValue();
        if (old.EndsWith(ui(extensions[lastFormat])))
          old.RemoveLast(extensions[lastFormat].size());
        name->ChangeValue(old + ui(extensions[mode]));
      }
      lastFormat = mode;
    }
    const int choice = mode == 3 ? setting->GetSelection() : -1;
    if (choice != lastChoice) {
      if (lastChoice >= 0)
        saved[lastChoice] = targetText->GetValue();
      if (choice >= 0) {
        if (choice == 2 && (lastChoice == 0 || lastChoice == 1) &&
            !manualPlan.empty())
          saved[2] = ui(manualPlan);
        targetText->ChangeValue(saved[choice]);
        const wxString captions[] = {wxS("最终倍率"), wxS("最终大小"),
                                     wxS("各层（逗号分隔）"),
                                     wxS("层数（1–7）")};
        targetLabel->SetLabel(captions[choice]);
        targetText->SetHint(
            choice == 1   ? wxS("例如 1048576 B、10 MB 或 1.5 MiB")
            : choice == 2 ? wxS("例如 2000,4000；@ 字节数可锁定某一层")
                          : wxString());
      }
      targetLabel->Show(choice >= 0);
      targetText->Show(choice >= 0);
      lastChoice = choice;
    }
    manualPlan.clear();
    if (!editedName) {
      wxString stem =
          sources.size() == 1 ? label(sources[0].filename()) : wxS("Archive");
      name->ChangeValue(stem + ui(extensions[mode]));
    }
    wxString info;
    bool valid = false;
    try {
      auto dest = output();
      auto folder = dest.parent_path();
      if (sources.empty())
        info = wxS("请选择文件或文件夹。");
      else if (directory->IsEmpty() ||
               !fs::is_directory(pathOf(directory->GetValue())))
        info = wxS("请选择有效的保存目录。");
      else if (name->IsEmpty() ||
               pathOf(name->GetValue()).filename() !=
                   pathOf(name->GetValue()) ||
               name->GetValue() == "." || name->GetValue() == "..")
        info = wxS("请输入文件名。");
      else if (!name->GetValue().Lower().EndsWith(ui(extensions[mode])))
        info = wxS("文件名应以 ") + ui(extensions[mode]) + wxS(" 结尾。");
      else if (fs::exists(dest))
        info = wxS("此文件名已存在，请更换名称。");
      else if (mode == 3) {
        if (sources.size() != 1 || !fs::is_regular_file(sources.front()))
          info = wxS("反向压缩每次接受一个普通文件。");
        else {
          uint64_t total;
          std::vector<uint64_t> sizes;
          if (choice == 3) {
            inflate7z::Archive plan(sources.front(), value(), true);
            total = plan.total;
            sizes = plan.sizes;
          } else {
            auto spec = reverseSpec();
            auto plan = inflate7z::target::make(sources.front(),
                                                fs::file_size(sources.front()),
                                                spec[0], spec[1]);
            sizes = plan.sizes;
            total = plan.total;
            if (!plan.by_layer) {
              info = wxS("目标 ") + ui(std::to_string(plan.requested)) +
                     wxS(" B   ·   ");
              if (total == plan.requested)
                info += wxS("精确命中");
              else
                info += wxS("差额 ") +
                        ui((total < plan.requested ? "−" : "+") +
                           std::to_string(inflate7z::target::distance(
                               total, plan.requested))) +
                        wxS(" B");
              info += wxS("\n");
            }
            for (size_t i = 1; i < sizes.size(); ++i) {
              if (i > 1) {
                info += wxS(" → ");
                manualPlan += ",";
              }
              info += ui(std::to_string(sizes[i])) +
                      wxString::Format(wxS(" B (%.4g×)"),
                                       double(sizes[i]) / sizes[i - 1]);
              manualPlan += "@" + std::to_string(sizes[i]);
            }
            if (sizes.size() > 1)
              info += wxS("\n");
          }
          uint64_t free = fs::space(folder).available;
          info +=
              wxS("归档 ") + ui(std::to_string(total)) + wxS(" B") +
              (sizes.front() ? wxString::Format(wxS("   ·   %.6g 倍"),
                                                double(total) / sizes.front())
                             : wxString()) +
              wxS("   ·   可用空间 ") + bytes(free);
          valid = total <= free && total <= INT64_MAX;
          if (!valid)
            info += wxS("   ·   空间不足，请减少层数或更换位置。");
        }
      } else
        valid = true;
    } catch (const std::overflow_error &) {
      info = wxS("该层数超出 7z 格式容量，请减少层数。");
    } catch (const std::exception &e) {
      info = ui(e.what());
    }
    summary->SetLabel(info);
    submit->Enable(valid);
    Layout();
  }

public:
  explicit NewArchiveDialog(wxWindow *parent, const std::vector<path> &initial)
      : wxDialog(parent, wxID_ANY, wxS("新建压缩包"), wxDefaultPosition,
                 wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER) {
    auto root = new wxBoxSizer(wxVERTICAL);
    auto content = new wxBoxSizer(wxVERTICAL);
    auto bar = new wxBoxSizer(wxHORIZONTAL);
    bar->Add(new wxStaticText(this, wxID_ANY, wxS("输入项目")), 0,
             wxALIGN_CENTER_VERTICAL);
    bar->AddStretchSpacer();
    auto file = new wxButton(this, wxID_ANY, wxS("添加文件…"));
    auto folder = new wxButton(this, wxID_ANY, wxS("添加文件夹…"));
    auto remove = new wxButton(this, wxID_ANY, wxS("移除"));
    for (auto b : {file, folder, remove})
      bar->Add(b, 0, wxLEFT, 5);
    content->Add(bar, 0, wxEXPAND | wxBOTTOM, 6);
    items = new wxListBox(this, wxID_ANY, wxDefaultPosition,
                          FromDIP(wxSize(620, 125)));
    content->Add(items, 1, wxEXPAND | wxBOTTOM, 14);
    auto grid = new wxFlexGridSizer(2, 8, 12);
    grid->AddGrowableCol(1);
    auto row = [&](const wxString &title, wxWindow *w) {
      auto l = new wxStaticText(this, wxID_ANY, title);
      grid->Add(l, 0, wxALIGN_CENTER_VERTICAL);
      grid->Add(w, 1, wxEXPAND);
      return l;
    };
    format = new wxChoice(this, wxID_ANY);
    for (auto s : {wxS("ZIP"), wxS("7z"), wxS("tar.gz"), wxS("反向压缩 (.7z)")})
      format->Append(s);
    format->SetSelection(0);
    row(wxS("格式"), format);
    setting = new wxChoice(this, wxID_ANY);
    settingLabel = row(wxS("压缩级别"), setting);
    targetText = new wxTextCtrl(this, wxID_ANY);
    targetLabel = row(wxS("目标"), targetText);
    targetText->Hide();
    targetLabel->Hide();
    name = new wxTextCtrl(this, wxID_ANY);
    row(wxS("文件名"), name);
    auto drow = new wxBoxSizer(wxHORIZONTAL);
    directory = new wxTextCtrl(this, wxID_ANY, {}, wxDefaultPosition,
                               wxDefaultSize, wxTE_READONLY);
    auto pick = new wxButton(this, wxID_ANY, wxS("选择…"));
    drow->Add(directory, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, 5);
    drow->Add(pick);
    grid->Add(new wxStaticText(this, wxID_ANY, wxS("保存到")), 0,
              wxALIGN_CENTER_VERTICAL);
    grid->Add(drow, 1, wxEXPAND);
    content->Add(grid, 0, wxEXPAND);
    summary = new wxStaticText(this, wxID_ANY, " ", wxDefaultPosition,
                               FromDIP(wxSize(600, 84)), wxST_NO_AUTORESIZE);
    content->Add(summary, 0, wxTOP | wxEXPAND, 10);
    root->Add(content, 1, wxALL | wxEXPAND, 16);
    auto buttons = CreateSeparatedButtonSizer(wxOK | wxCANCEL);
    root->Add(buttons, 0, wxALL | wxEXPAND, 10);
    submit = static_cast<wxButton *>(FindWindow(wxID_OK));
    submit->SetLabel(wxS("创建"));
    SetSizerAndFit(root);
    SetMinSize(GetSize());
    CentreOnParent();
    file->Bind(wxEVT_BUTTON, [this](auto &) {
      wxFileDialog d(this, wxS("选择文件"), {}, {},
                     wxFileSelectorDefaultWildcardStr,
                     wxFD_OPEN | wxFD_FILE_MUST_EXIST | wxFD_MULTIPLE);
      if (d.ShowModal() == wxID_OK) {
        wxArrayString names;
        d.GetPaths(names);
        std::vector<path> f;
        for (auto &n : names)
          f.push_back(pathOf(n));
        add(f);
      }
    });
    folder->Bind(wxEVT_BUTTON, [this](auto &) {
      wxDirDialog d(this, wxS("选择文件夹"));
      if (d.ShowModal() == wxID_OK)
        add({pathOf(d.GetPath())});
    });
    remove->Bind(wxEVT_BUTTON, [this](auto &) {
      auto i = items->GetSelection();
      if (i != wxNOT_FOUND) {
        sources.erase(sources.begin() + i);
        items->Delete(i);
        refresh();
      }
    });
    pick->Bind(wxEVT_BUTTON, [this](auto &) {
      wxDirDialog d(this, wxS("选择保存目录"), directory->GetValue());
      if (d.ShowModal() == wxID_OK) {
        directory->ChangeValue(d.GetPath());
        refresh();
      }
    });
    targetText->Bind(wxEVT_TEXT, [this](auto &) { refresh(); });
    name->Bind(wxEVT_TEXT, [this](auto &) {
      editedName = true;
      refresh();
    });
    for (auto c : {format, setting})
      c->Bind(wxEVT_CHOICE, [this](auto &) { refresh(); });
    items->SetDropTarget(new Drop([this](auto f) { add(f); }));
    add(initial);
  }
  const auto &files() const { return sources; }
  Format method() const { return static_cast<Format>(format->GetSelection()); }
  path output() const {
    return pathOf(directory->GetValue()) / pathOf(name->GetValue());
  }
  int value() const {
    static const int levels[] = {1, 5, 9};
    if (method() != Format::reverse)
      return levels[setting->GetSelection()];
    if (setting->GetSelection() != 3)
      return 1;
    unsigned n = inflate7z::parse_layers(utf8(targetText->GetValue()).c_str());
    if (n > 7)
      throw std::invalid_argument("层数必须在 1 至 7 之间");
    return n;
  }
  std::vector<std::string> reverseSpec() const {
    if (method() != Format::reverse || setting->GetSelection() == 3)
      return {};
    static const char *options[] = {"--ratio", "--size", "--layers"};
    return {options[setting->GetSelection()], utf8(targetText->GetValue())};
  }
};

enum { IdCreate = wxID_HIGHEST + 1, IdOpen, IdAll, IdSelected, IdTest, IdUp };
class Frame : public wxFrame {
  wxListCtrl *listView;
  wxSimplebook *pages;
  wxStaticText *location;
  wxToolBar *toolbar;
  path archive;
  std::string folder;
  std::vector<desk::Entry> entries;
  struct Row {
    std::string name, full, size, date;
    bool dir;
  };
  std::vector<Row> rows;
  desk::Tools tools = engines();
  bool working = false;
  template <class F> bool perform(wxString title, F task) {
    if (working)
      return false;
    working = true;
    desk::Job job;
    bool success = false;
    try {
      wxProgressDialog progress(title, title, 100, this,
                                wxPD_APP_MODAL | wxPD_CAN_ABORT |
                                    wxPD_ELAPSED_TIME | wxPD_AUTO_HIDE);
      auto done = std::async(std::launch::async, [&] { task(job); });
      while (done.wait_for(std::chrono::milliseconds(60)) !=
             std::future_status::ready) {
        int pct = job.percent.load();
        if (!(pct < 0 ? progress.Pulse() : progress.Update(pct)))
          job.cancel = true;
      }
      done.get();
      success = true;
    } catch (const std::exception &e) {
      SetStatusText(ui(e.what()));
      if (!job.cancel)
        wxMessageBox(ui(e.what()), title, wxOK | wxICON_ERROR, this);
    }
    working = false;
    return success;
  }
  void enable() {
    bool opened = !archive.empty();
    toolbar->EnableTool(IdAll, opened);
    toolbar->EnableTool(IdTest, opened);
    toolbar->EnableTool(IdSelected,
                        opened && listView->GetSelectedItemCount() > 0);
    toolbar->EnableTool(IdUp, !folder.empty());
  }
  void render() {
    std::map<std::string, Row> children;
    for (const auto &entry : entries) {
      auto n = entry.name;
      while (n.rfind("./", 0) == 0)
        n.erase(0, 2);
      if (n.rfind(folder, 0) != 0)
        continue;
      std::string rel = n.substr(folder.size());
      auto cut = rel.find('/');
      std::string name = rel.substr(0, cut);
      if (name.empty() || name == ".")
        continue;
      bool dir = cut != std::string::npos || entry.directory;
      auto &row = children[name];
      if (row.name.empty() || cut == std::string::npos)
        row = {name, folder + name, dir ? "" : entry.bytes,
               cut == std::string::npos ? entry.modified : "", dir};
    }
    rows.clear();
    for (auto &pair : children)
      rows.push_back(pair.second);
    std::stable_sort(rows.begin(), rows.end(),
                     [](auto &a, auto &b) { return a.dir > b.dir; });
    listView->Freeze();
    listView->DeleteAllItems();
    for (size_t i = 0; i < rows.size(); ++i) {
      auto &r = rows[i];
      long index = listView->InsertItem(i, ui(r.name), r.dir ? 0 : 1);
      wxString size = ui(r.size);
      if (!r.size.empty()) {
        try {
          size = bytes(std::stoull(r.size));
        } catch (const std::exception &) {
        }
      }
      listView->SetItem(index, 1, size);
      listView->SetItem(index, 2, r.dir ? wxS("文件夹") : wxS("文件"));
      listView->SetItem(index, 3, ui(r.date));
    }
    listView->Thaw();
    location->SetLabel(label(archive.filename()) + ui("  /  " + folder));
    SetTitle(label(archive.filename()) + " — Inflate7z");
    pages->SetSelection(1);
    enable();
    Layout();
    SetStatusText(wxString::Format(wxS("%zu 个项目"), rows.size()));
  }
  void up() {
    if (folder.empty())
      return;
    folder.pop_back();
    auto slash = folder.rfind('/');
    folder = slash == std::string::npos ? "" : folder.substr(0, slash + 1);
    render();
  }
  void pick() {
    wxFileDialog d(this, wxS("打开压缩包"), {}, {},
                   wxS("归档文件|*.zip;*.7z;*.rar;*.tar;*.gz;*.tgz|所有文件|*"),
                   wxFD_OPEN | wxFD_FILE_MUST_EXIST);
    if (d.ShowModal() == wxID_OK)
      open(pathOf(d.GetPath()));
  }
  void create(const std::vector<path> &inputs) {
    NewArchiveDialog d(this, inputs);
    if (d.ShowModal() != wxID_OK)
      return;
    auto src = d.files();
    auto out = d.output();
    auto format = d.method();
    int level = d.value();
    auto spec = d.reverseSpec();
    if (perform(wxS("正在创建归档"), [&](auto &j) {
          desk::create(tools, src, out, format, level, j, spec);
        }))
      open(out);
  }
  void extract(bool selected) {
    if (archive.empty())
      return;
    std::vector<std::string> names;
    if (selected) {
      for (long i = -1; (i = listView->GetNextItem(
                             i, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED)) != -1;)
        names.push_back(rows.at(i).full);
      if (names.empty())
        return;
    }
    wxDirDialog d(this, wxS("选择提取位置（将新建同名文件夹）"),
                  label(archive.parent_path()));
    if (d.ShowModal() != wxID_OK)
      return;
    auto dest = desk::suggestedFolder(archive, pathOf(d.GetPath()));
    if (perform(wxS("正在提取"), [&](auto &j) {
          desk::extract(tools, archive, names, dest, j);
        }))
      SetStatusText(wxS("已提取到 ") + label(dest));
  }

public:
  Frame()
      : wxFrame(nullptr, wxID_ANY, "Inflate7z", wxDefaultPosition,
                wxSize(920, 570)) {
    SetMinSize(FromDIP(wxSize(660, 400)));
    Centre();
    toolbar = CreateToolBar(wxTB_HORIZONTAL | wxTB_TEXT | wxTB_FLAT);
    auto tool = [&](int id, wxString title, const wxArtID &icon) {
      toolbar->AddTool(
          id, title,
          wxArtProvider::GetBitmapBundle(icon, wxART_TOOLBAR, wxSize(24, 24)),
          title);
    };
    tool(IdCreate, wxS("新建"), wxART_NEW);
    tool(IdOpen, wxS("打开"), wxART_FILE_OPEN);
    toolbar->AddSeparator();
    tool(IdSelected, wxS("提取所选"), wxART_GO_DOWN);
    tool(IdAll, wxS("全部解压"), wxART_FOLDER_OPEN);
    tool(IdTest, wxS("测试"), wxART_TICK_MARK);
    toolbar->AddSeparator();
    tool(IdUp, wxS("上一级"), wxART_GO_UP);
    toolbar->Realize();
    auto root = new wxBoxSizer(wxVERTICAL);
    location = new wxStaticText(this, wxID_ANY, wxS("归档浏览器"));
    root->Add(location, 0, wxALL | wxEXPAND, 12);
    pages = new wxSimplebook(this);
    auto empty = new wxPanel(pages);
    auto e = new wxBoxSizer(wxVERTICAL);
    e->AddStretchSpacer();
    auto prompt = new wxStaticText(empty, wxID_ANY, wxS("拖入归档以浏览文件"));
    auto font = prompt->GetFont();
    font.SetPointSize(font.GetPointSize() + 4);
    prompt->SetFont(font);
    e->Add(prompt, 0, wxALIGN_CENTER | wxBOTTOM, 10);
    auto start = new wxButton(empty, IdOpen, wxS("打开压缩包…"));
    e->Add(start, 0, wxALIGN_CENTER);
    e->AddStretchSpacer();
    empty->SetSizer(e);
    pages->AddPage(empty, wxS("打开"));
    listView = new wxListCtrl(pages, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                              wxLC_REPORT);
    auto icons = new wxImageList(16, 16);
    for (auto id : {wxART_FOLDER, wxART_NORMAL_FILE})
      icons->Add(wxArtProvider::GetBitmap(id, wxART_OTHER, wxSize(16, 16)));
    listView->AssignImageList(icons, wxIMAGE_LIST_SMALL);
    listView->AppendColumn(wxS("名称"), wxLIST_FORMAT_LEFT, 365);
    listView->AppendColumn(wxS("大小"), wxLIST_FORMAT_RIGHT, 110);
    listView->AppendColumn(wxS("类型"), wxLIST_FORMAT_LEFT, 90);
    listView->AppendColumn(wxS("修改时间"), wxLIST_FORMAT_LEFT, 180);
    pages->AddPage(listView, wxS("文件"));
    root->Add(pages, 1, wxEXPAND);
    SetSizer(root);
    CreateStatusBar();
    auto menu = new wxMenu;
    menu->Append(IdCreate, wxS("新建压缩包…\tCtrl+N"));
    menu->Append(IdOpen, wxS("打开…\tCtrl+O"));
    menu->AppendSeparator();
    menu->Append(wxID_EXIT, wxS("退出"));
    auto mb = new wxMenuBar;
    mb->Append(menu, wxS("文件"));
    SetMenuBar(mb);
    Bind(wxEVT_MENU, [this](auto &) { create({}); }, IdCreate);
    Bind(wxEVT_MENU, [this](auto &) { pick(); }, IdOpen);
    Bind(wxEVT_MENU, [this](auto &) { Close(); }, wxID_EXIT);
    start->Bind(wxEVT_BUTTON, [this](auto &) { pick(); });
    Bind(wxEVT_TOOL, [this](wxCommandEvent &ev) {
      switch (ev.GetId()) {
      case IdCreate:
        create({});
        break;
      case IdOpen:
        pick();
        break;
      case IdSelected:
        extract(true);
        break;
      case IdAll:
        extract(false);
        break;
      case IdTest:
        if (perform(wxS("正在测试归档"),
                    [&](auto &j) { desk::test(tools, archive, j); }))
          SetStatusText(wxS("完整性测试通过"));
        break;
      case IdUp:
        up();
        break;
      default:
        ev.Skip();
      }
    });
    listView->Bind(wxEVT_LIST_ITEM_SELECTED, [this](auto &) { enable(); });
    listView->Bind(wxEVT_LIST_ITEM_DESELECTED, [this](auto &) { enable(); });
    listView->Bind(wxEVT_LIST_ITEM_ACTIVATED, [this](wxListEvent &ev) {
      const auto &r = rows.at(ev.GetIndex());
      if (r.dir) {
        folder = r.full + "/";
        render();
      } else
        extract(true);
    });
    auto drop = [this](std::vector<path> f) {
      if (working)
        return;
      if (f.size() == 1 && archiveName(f[0]))
        open(f[0]);
      else
        create(f);
    };
    empty->SetDropTarget(new Drop(drop));
    listView->SetDropTarget(new Drop(drop));
    Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent &e) {
      if (working && e.CanVeto())
        e.Veto();
      else
        e.Skip();
    });
    enable();
  }
  bool open(const path &p) {
    auto abs = fs::absolute(p);
    std::vector<desk::Entry> next;
    if (!perform(wxS("正在打开归档"),
                 [&](auto &j) { next = desk::list(tools, abs, j); }))
      return false;
    archive = abs;
    entries.swap(next);
    folder.clear();
    render();
    return true;
  }
  size_t visibleCount() const { return rows.size(); }
};
class App : public wxApp {
  Frame *frame = nullptr;
  std::vector<path> pending;

public:
  bool OnInit() override {
    SetAppName("Inflate7z");
    frame = new Frame;
    frame->Show();
    SetTopWindow(frame);
    if (argc == 4 && wxString(argv[1]) == "--verify-ui") {
      auto marker = pathOf(argv[2]);
      auto sample = fs::absolute(pathOf(argv[3]));
      CallAfter([this, marker, sample] {
        bool ok = frame->open(sample) && frame->IsShown() &&
                  frame->visibleCount() > 0;
        std::ofstream out(marker);
        out << (ok ? "visible" : "failed");
        out.close();
        frame->Close();
      });
      return true;
    }
    if (argc > 1)
      pending.push_back(pathOf(argv[1]));
    if (!pending.empty()) {
      auto p = pending.back();
      pending.clear();
      CallAfter([this, p] { frame->open(p); });
    }
    return true;
  }
#ifdef __APPLE__
  void MacOpenFile(const wxString &f) override {
    if (frame) {
      auto p = pathOf(f);
      CallAfter([this, p] { frame->open(p); });
    } else
      pending.push_back(pathOf(f));
  }
#endif
};
wxIMPLEMENT_APP(App);
